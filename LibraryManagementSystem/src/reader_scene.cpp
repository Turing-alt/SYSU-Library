#include "reader_scene.h"
#include "main_window.h"
#include "particle_layer.h"
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QQuickWidget>
#include <QQuickItem>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QScopedValueRollback>
#include <QSqlQuery>
#include <QQmlError>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QUrl>
#include <algorithm>

using namespace library;
namespace {
using Map = QVariantMap;
using List = QVariantList;
QString date(QDateTime time) {return time.toLocalTime().toString("yyyy.MM.dd  HH:mm");}
Map fail(QString message) {return {{"error",message.isEmpty()?QString("操作未完成，请刷新后重试。"):message}};}
template<typename T> bool ok(const Result<T> &r){return r.code==Error::None && r.data.has_value();}
template<typename T> Map done(const Result<T> &r){return ok(r)?Map{{"success",true}}:fail(r.message);}

Map card(const BookCard &b)
{
    return {{"id",b.bookId},{"title",b.title},{"english",b.englishTitle},{"author",b.author},
        {"publisher",b.publisher},{"category",b.category.isEmpty()?QString("未分类"):b.category},
        {"year",b.publicationYear?QString::number(*b.publicationYear):QString("未录入")},
        {"pages",b.pageCount?QString::number(*b.pageCount):QString()},
        {"stock",b.inventory.available},{"total",b.inventory.total}};
}
Map receipt(const ReservationReceipt &r)
{
    return {{"id",r.reservationId},{"book",r.bookId},{"title",r.title},{"status",r.status},
        {"reader",r.readerName},{"allocated",date(r.allocatedAt)},{"expires",date(r.expiresAt)},
        {"deadline",r.expiresAt.toMSecsSinceEpoch()},
        {"active",r.status=="待取书" && r.expiresAt>QDateTime::currentDateTime()}};
}
}

ReaderScene::ReaderScene(MainWindow *window,QPushButton *theme)
    :host(window),toggle(theme),quick(new QQuickWidget(this)),layer(new ParticleLayer(this))
{
    auto *box=new QVBoxLayout(this);
    box->setContentsMargins(0,0,0,0);
    box->addWidget(quick);
    connect(layer,&ParticleLayer::availabilityChanged,this,&ReaderScene::particleChanged);
    quick->setResizeMode(QQuickWidget::SizeRootObjectToView);
    quick->setInitialProperties({{"api",QVariant::fromValue(this)}});
    quick->setSource(QUrl("qrc:/qt/qml/LibraryReader/src/qml/Reader.qml"));
}

void ReaderScene::enter(QString page,int id)
{
    if (!quick->rootObject()) {
        host->screens_->setCurrentWidget(host->welcome_);
        host->setFeedback(quick->errors().isEmpty()?"界面加载失败":quick->errors().first().toString(),true);
        return;
    }
    host->screens_->setCurrentWidget(this);
    quick->setFocus();
    QMetaObject::invokeMethod(quick->rootObject(),"enter",Q_ARG(QVariant,page),Q_ARG(QVariant,id));
}
void ReaderScene::start(bool search) {enter(search?"search":"home");}
void ReaderScene::open(Id id) {enter("detail",id);}
void ReaderScene::signIn() {enter("login",host->role_->currentIndex());}
bool ReaderScene::light() const {return QSettings().value("light",false).toBool();}
bool ReaderScene::particleReady() const {return layer->available();}
void ReaderScene::toggleTheme(){toggle->click();}
void ReaderScene::particles(QString scene,bool day){layer->setScene(scene,day);}
void ReaderScene::exitReader(bool logged)
{
    if(logged) host->logout();
    else {host->feedback_->clear();host->screens_->setCurrentWidget(host->welcome_);}
}
QString ReaderScene::authenticate(QString account,QString password)
{
    host->account_->setText(account);
    host->password_->setText(password);
    host->login();
    host->password_->clear();
    return host->service_ && host->service_->session()?QString():host->feedback_->text();
}

bool ReaderScene::connectionLost() const
{
    if (!host->database_ || !host->database_->isOpen()) return true;
    // A dropped MySQL connection can still report isOpen(). Probe only after a failure.
    QSqlQuery probe(*host->database_);
    return !probe.exec("SELECT 1") || !probe.next();
}

void ReaderScene::reconnect()
{
    if (writing) return;
    host->disconnectDatabase();
    host->account_->clear();
    host->databasePassword_->clear();
    host->screens_->setCurrentWidget(host->setup_);
    host->databasePassword_->setFocus();
    host->setFeedback("请重新连接并登录，核对上次操作的结果后再决定是否重试。");
}

Map ReaderScene::request(const QString &op,const Map &args)
{
    auto result=dispatch(op,args);
    if (result.contains("error") && host->service_ && !writing && connectionLost()) {
        return {{"offline",true},{"error","数据库连接已断开。请重新连接并登录，先核对上次操作的结果，再决定是否重试。"}};
    }
    return result;
}

Map ReaderScene::dispatch(const QString &op,const Map &args)
{
    auto *s=host->service_.get();
    if(!s || !s->session()) return fail("请重新登录。");
    if(writing) return fail("请等待当前操作完成。");
    QScopedValueRollback<bool> lock(writing,true);
    if(s->session()->role==Role::Admin) return staffRequest(op,args);
    const Id id=args.value("id").toUInt();
    const int page=qMax(1,args.value("page").toInt());
    List items;
    if(op=="home" || op=="profile") {
        auto summary=s->getMyLoanSummary();
        if(!ok(summary)) return fail(summary.message);
        const auto &l=*summary.data;
        Map out{{"name",s->session()->name},{"type",s->session()->readerType},{"account",host->account_->text()},
            {"borrowed",l.borrowedCount},{"limit",l.borrowLimit},{"overdue",l.overdueCount},{"pending",l.pendingPickupCount}};
        if(op=="home") {
            auto notices=s->listAnnouncements();
            if(ok(notices)) for(const auto &n:*notices.data) if(n.unread){out["noticeDot"]=true;break;}
        }
        if(op=="profile") {
            // A failed secondary lookup must not hide the reader's identity or imply zero records.
            auto reservations=s->getMyReservations();
            if(ok(reservations)) {
                int active=l.pendingPickupCount;
                for(const auto &q:reservations.data->queues)
                    if(q.status=="排队中") ++active;
                out["queued"]=active;
            }
            auto favorites=s->getMyFavorites();
            if(ok(favorites)) out["saved"]=favorites.data->size();
            auto messages=s->getMyMessages();
            if(ok(messages)) {
                int unread=0;
                for(const auto &m:*messages.data) if(!m.isRead) ++unread;
                out["mail"]=messages.data->size();
                out["unread"]=unread;
            }
            auto purchases=s->getMyPurchaseRequests();
            if(ok(purchases)) out["suggested"]=purchases.data->size();
        } else {
            auto featured=s->getRecommendedBooks(1);
            if(!ok(featured)) out["warning"]=featured.message;
            else if(!featured.data->isEmpty()) {
                auto b=s->getBookDetail(featured.data->first().bookId);
                if(ok(b)) {auto info=card(*b.data);info["synopsis"]=b.data->synopsis;out["pick"]=info;}
                else out["warning"]=b.message;
            }
        }
        return out;
    }
    if(op=="results" || op=="browse") {
        QStringList cats{"全部分类"};
        for(int n=op=="results"?page:1;;++n) {
            auto r=s->searchBooks(op=="results"?args.value("query").toString().trimmed():QString(),n,op=="results"?20:100);
            if(!ok(r)) return fail(r.message);
            for(const auto &b:r.data->items) {
                auto info=card(b);
                items<<info;
                auto cat=info["category"].toString();
                if(!cats.contains(cat)) cats<<cat;
            }
            if(op=="results" || r.data->items.isEmpty() || quint64(items.size())>=r.data->total)
                return {{"items",items},{"total",r.data->total},{"categories",cats}};
        }
    }
    if(op=="recommended" || op=="favorites" || op=="allFavorites") {
        const bool saved=op!="recommended";
        auto r=saved?s->getMyFavorites():args.value("tab").toInt()?s->getPersonalizedBooks(24):s->getRecommendedBooks(24);
        if(!ok(r)) return fail(r.message);
        auto &books=*r.data;
        QStringList categories{"全部分类"};
        // getMyFavorites orders by collection time descending, then book ID.
        if(op=="favorites" && books.size()>5) books.resize(5);
        if(op=="allFavorites") {
            const auto query=args.value("query").toString().trimmed();
            const auto category=args.value("category").toString();
            books.removeIf([&](const BookCard &b){
                const auto subject=b.category.isEmpty()?QString("未分类"):b.category;
                if(!categories.contains(subject)) categories.append(subject);
                return (!category.isEmpty() && subject!=category) ||
                    (!query.isEmpty() && !b.title.contains(query,Qt::CaseInsensitive)
                     && !b.englishTitle.contains(query,Qt::CaseInsensitive)
                     && !b.author.contains(query,Qt::CaseInsensitive) && QString::number(b.bookId)!=query);
            });
            if(!category.isEmpty() && !categories.contains(category)) categories.append(category);
            if(args.value("byTitle").toBool())
                std::stable_sort(books.begin(),books.end(),[](const BookCard &a,const BookCard &b){
                    return QString::localeAwareCompare(a.title,b.title)<0;
                });
        }
        const int total=books.size();
        constexpr int perPage=10;
        const int current=qMin(page,qMax(1,(total+perPage-1)/perPage));
        if(op=="allFavorites") books=books.mid((current-1)*perPage,perPage);
        for(const auto &b:books) {
            auto info=card(b);
            if(saved) {
                info["savedAt"]=b.favoritedAt.toString("yyyy-MM-dd");
                const auto path=b.coverPath.trimmed();
                const QUrl url(path);
                if(url.scheme()=="https" || url.scheme()=="http" || url.scheme()=="qrc" || url.isLocalFile())
                    info["cover"]=url;
                else if(!path.isEmpty()) {
                    QFileInfo file(path);
                    if(file.isRelative() && !file.isFile())
                        file.setFile(QDir(QCoreApplication::applicationDirPath()),path);
                    if(file.isFile()) info["cover"]=QUrl::fromLocalFile(file.absoluteFilePath());
                }
            }
            items<<info;
        }
        if(op=="allFavorites")
            return {{"items",items},{"total",total},{"categories",categories},{"page",current}};
        if(op=="recommended") {
            Map out{{"items",items},{"total",total}};
            auto stats=s->getLoanStatistics();
            if(!ok(stats)) out["rankingError"]=stats.message;
            else {
                List ranking;
                for(const auto &b:*stats.data)
                    ranking<<Map{{"id",b.bookId},{"title",b.title},{"author",b.author},{"count",b.count}};
                out["ranking"]=ranking;
            }
            return out;
        }
    } else if(op=="detail") {
        auto r=s->getBookDetail(id);
        if(!ok(r)) return fail(r.message);
        const auto &b=*r.data;
        auto out=card(b);
        out["isbn"]=b.isbn;
        out["synopsis"]=b.synopsis;
        out["reason"]=b.unavailableReason;
        out["receipt"]=b.reservationId.value_or(0);
        QString action;
        switch(b.action) {
        case BookAction::Reserve:action="reserve";break;
        case BookAction::JoinWaitlist:action="queue";break;
        case BookAction::ViewReceipt:action="receipt";break;
        case BookAction::PurchaseRequest:action="purchase";break;
        case BookAction::None:break;
        }
        if(action!="receipt") {
            auto list=s->getMyReservations();
            if(!ok(list)) return fail(list.message);
            for(const auto &q:list.data->queues)
                if(q.bookId==id && q.status=="排队中"){action="";out["reason"]="已在排队中，请在我的预约中查看顺位。";}
        }
        out["action"]=action;
        auto fav=s->isFavorite(id);
        if(ok(fav)) out["favorite"]=*fav.data;
        else out["favoriteError"]=fav.message;
        auto related=s->getRelatedBooks(id,4);
        if(ok(related)) for(const auto &x:*related.data) items<<card(x);
        else out["warning"]=related.message;
        out["items"]=items;
        return out;
    } else if(op=="loans") {
        auto r=s->getMyActivity(ActivityTab(qBound(0,args.value("tab").toInt(),4)),page,10);
        if(!ok(r)) return fail(r.message);
        for(const auto &x:r.data->items) {
            const bool pending=x.recordKind==RecordKind::Reservation;
            const auto when=pending?x.expiresAt:x.returnedAt.isValid()?x.returnedAt:x.dueAt;
            Map row{{"id",x.recordId},{"book",x.bookId},{"title",x.title},{"status",x.status},{"pending",pending},
                {"returned",x.returnedAt.isValid()},{"time",date(when)},{"days",QDate::currentDate().daysTo(when.toLocalTime().date())},
                {"renewals",x.renewalCount},{"barcode",x.barcode}};
            auto info=s->getBookDetail(x.bookId);
            if(ok(info)) {
                QStringList byline;
                if(!info.data->englishTitle.isEmpty()) byline<<info.data->englishTitle;
                if(!info.data->author.isEmpty()) byline<<info.data->author;
                row["byline"]=byline.join("  /  ");
            }
            items<<row;
        }
        return {{"items",items},{"total",r.data->total},{"name",s->session()->name}};
    } else if(op=="requests") {
        auto r=s->getMyReservations();
        if(!ok(r)) return fail(r.message);
        for(const auto &x:r.data->reservations) items<<receipt(x);
        for(const auto &x:r.data->queues)
            items<<Map{{"queue",true},{"id",x.queueId},{"book",x.bookId},{"title",x.title},{"status",x.status},
                {"active",x.status=="排队中"},{"position",x.position.value_or(0)},{"allocated",date(x.joinedAt)}};
    } else if(op=="readNotice") {
        return done(s->markNoticeRead(id,args.value("revision").toULongLong()));
    } else if(op=="notices" || op=="article") {
        auto r=s->listAnnouncements();
        if(!ok(r)) return fail(r.message);
        Map article;
        for(const auto &x:*r.data) {
            Map row{{"id",x.noticeId},{"title",x.title},{"meta",date(x.publishedAt)},{"pinned",x.pinState=="置顶中"},
                    {"revision",x.revision},{"unread",x.unread}};
            if(op=="article" && x.noticeId==id) {
                article=row;
                article["text"]=x.body;
                article["department"]=x.options.department;
                article["links"]=x.options.links.split('\n',Qt::SkipEmptyParts);
            }
            items<<row;
        }
        if(op=="article"){
            if(article.isEmpty()) return fail("公告已删除，请返回列表。");
            return {{"article",article},{"items",items}};
        }
    } else if(op=="messages") {
        auto r=s->getMyMessages();
        if(!ok(r)) return fail(r.message);
        for(const auto &x:*r.data) items<<Map{{"id",x.messageId},{"title",x.title},{"text",x.body},
            {"arrivalBook",x.type=="荐购到书"?x.bookId:0},
            {"meta",date(x.sentAt)+"    "+x.type},{"unread",!x.isRead}};
    } else if(op=="purchases") {
        auto r=s->getMyPurchaseRequests();
        if(!ok(r)) return fail(r.message);
        for(const auto &x:*r.data) items<<Map{{"title",x.title},{"meta",date(x.submittedAt)+"    "+x.decision},
            {"text",x.reason+"\n\n馆员回复    "+(x.reply.isEmpty()?QString("暂无回复"):x.reply)}};
    } else if(op=="receipt" || op=="reserve") {
        auto r=op=="receipt"?s->getMyReservationReceipt(id):s->reserveBook(id);
        if(ok(r) || (r.code==Error::DuplicateRequest && r.data)) return receipt(*r.data);
        return fail(r.message);
    } else if(op=="renew") {
        auto r=s->renewMyLoan(id);
        if(!ok(r)) return fail(r.message);
        return {{"message","续借成功，应还时间为 "+date(r.data->dueAt)}};
    } else if(op=="queue") return done(s->joinWaitlist(id));
    else if(op=="cancelQueue") return done(s->cancelWaitlist(id));
    else if(op=="cancel") return done(s->cancelReservation(id));
    else if(op=="favorite") return done(s->setFavorite(id,args.value("value").toBool()));
    else if(op=="read") return done(s->markMessageAsRead(id));
    else if(op=="purchase") {
        RequestForm form{args.value("title").toString().trimmed(),args.value("author").toString().trimmed(),
                         args.value("isbn").toString().trimmed(),args.value("reason").toString().trimmed()};
        if(form.title.isEmpty() || form.reason.isEmpty()) return fail("请填写书名和荐购理由。");
        return done(s->submitPurchaseRequest(form));
    } else return fail("未知的读者操作。");
    return {{"items",items},{"total",items.size()}};
}
