#include "reader_scene.h"
#include "main_window.h"
#include <QSqlQuery>
#include <QRegularExpression>

using namespace library;
namespace {
using Map = QVariantMap;
using List = QVariantList;
QString stamp(const QDateTime &t) { return t.toLocalTime().toString("yyyy.MM.dd  HH:mm"); }
Map error(QString message) { return {{"error",message.isEmpty()?QString("操作未完成，请刷新后重试。"):message}}; }
template<class T> bool valid(const Result<T> &r) { return r.code==Error::None && r.data.has_value(); }
template<class T> Map saved(const Result<T> &r,const QString &message) {
    if(!valid(r)) return error(r.message);
    return {{"message",message}};
}
Map book(const BookCard &b) {
    return {{"id",b.bookId},{"title",b.title},{"author",b.author},{"publisher",b.publisher},
        {"category",b.category},{"english",b.englishTitle},{"cover",b.coverPath},
        {"year",b.publicationYear?QString::number(*b.publicationYear):QString()},
        {"pages",b.pageCount?QString::number(*b.pageCount):QString()},
        {"available",b.inventory.available},{"held",b.inventory.reserved},
        {"borrowed",b.inventory.borrowed},{"copies",b.inventory.total}};
}
Map copyRow(const CopyInfo &c) {
    return {{"id",c.bookId},{"title",c.title},{"code",c.barcode},{"location",c.location},
        {"status",c.status},{"source",c.pendingSource},{"time",stamp(c.statusAt)}};
}
Map loanRow(const LoanInfo &l) {
    return {{"id",l.loanId},{"title",l.title},{"code",l.barcode},{"account",l.accountNo},
        {"name",l.readerName},{"start",stamp(l.borrowedAt)},{"end",stamp(l.dueAt)},
        {"returned",stamp(l.returnedAt)},{"late",l.overdue},{"renewals",l.renewalCount},
        {"channel",l.borrowChannel==BorrowChannel::Counter?"柜台":l.borrowChannel==BorrowChannel::Kiosk?"自助机":"预约取书"},
        {"returnChannel",!l.returnChannel?"":*l.returnChannel==ReturnChannel::Counter?"柜台":"自助机"},
        {"reservation",l.reservationId.value_or(0)}};
}
}

QVariantMap ReaderScene::staffRequest(const QString &op,const Map &args)
{
    auto *s=host->service_.get();
    if(!s || !s->session() || s->session()->role!=Role::Admin) return error("请先登录馆员账号。");
    auto field=[&](QString key){return args.value(key).toString().trimmed();};
    const auto id=args.value("id").toUInt();
    const auto query=field("query"),code=field("code"),account=field("account");
    const int page=qMax(1,args.value("page").toInt()),tab=args.value("tab").toInt();
    const QString staff=QString("%1  ·  ADMIN-%2").arg(s->session()->name).arg(s->session()->id,2,10,QChar('0'));
    Map out{{"staff",staff}};
    List rows;
    if(op=="home") return out;
    if(op=="announcements") {
        auto notices=s->listAdminAnnouncements();
        if(!valid(notices)) return error(notices.message);
        for(const auto &n:*notices.data) {
            if(!query.isEmpty() && !n.title.contains(query,Qt::CaseInsensitive)
               && !n.body.contains(query,Qt::CaseInsensitive)
               && !n.publisherName.contains(query,Qt::CaseInsensitive)) continue;
            rows<<Map{{"id",n.noticeId},{"title",n.title},{"body",n.body},
                      {"publisher",n.publisherName.isEmpty()?QString("未记录"):n.publisherName},
                      {"time",stamp(n.publishedAt)},{"pinStart",n.options.start},{"pinEnd",n.options.end},
                      {"department",n.options.department},{"links",n.options.links},{"state",n.pinState.isEmpty()?"普通公告":n.pinState}};
        }
    } else if(op=="publishNotice" || op=="editNotice") {
        const QString title=field("title"), body=field("body");
        if(title.isEmpty() || body.isEmpty()) return error("请填写公告标题和正文。");
        const bool pin=args.value("pin").toBool();
        NoticeOptions fields{pin?field("pinStart"):QString(),pin?field("pinEnd"):QString(),field("department"),field("links")};
        if(pin && (fields.start.isEmpty()||fields.end.isEmpty())) return error("请填写置顶开始和结束时间。");
        return saved(s->saveAnnouncement(op=="publishNotice"?std::optional<Id>{}:std::optional<Id>{id},title,body,fields),
                     op=="publishNotice"?"公告已发布。":"公告已更新。");
    } else if(op=="deleteNotice") {
        return saved(s->deleteAnnouncement(id),"公告已删除。");
    } else if(op=="suggestions") {
        const auto filter=args.value("unreplied").toBool()?ReplyFilter::Unreplied:ReplyFilter::All;
        auto requests=s->listPurchaseRequests(query,filter);
        if(!valid(requests)) return error(requests.message);
        const QStringList decisions{"","待处理","已采纳","未采纳"};
        for(const auto &r:*requests.data) {
            if(tab && r.decision!=decisions.value(tab)) continue;
            rows<<Map{{"id",r.requestId},{"title",r.title},{"author",r.author},{"isbn",r.isbn},
                      {"reader",r.readerName},{"readerId",r.readerId},{"time",stamp(r.submittedAt)},
                      {"reason",r.reason},{"reply",r.reply},{"replied",r.replied},{"decision",r.decision},
                      {"bookId",r.bookId.value_or(0)},{"notified",r.notified}};
        }
    } else if(op=="replySuggestion") {
        if(field("reply").isEmpty()) return error("请填写回复内容。");
        return saved(s->replyToPurchaseRequest(id,field("reply")),"回复已保存，读者可在荐购记录中查看。");
    } else if(op=="acceptSuggestion" || op=="declineSuggestion") {
        const bool accepted=op=="acceptSuggestion";
        return saved(s->setPurchaseDecision(id,accepted),
                     accepted?"已采纳。可在「已采纳」中关联馆藏书目。":"已标记为未采纳。");
    } else if(op=="bindingBook") {
        auto detail=s->getBookDetail(id);
        if(!valid(detail)) return error(detail.message);
        return {{"title",detail.data->title},{"author",detail.data->author},
                {"isbn",detail.data->isbn},{"publisher",detail.data->publisher}};
    } else if(op=="bindSuggestion") {
        auto result=s->bindPurchaseRequestToBook(id,args.value("bookId").toUInt());
        if(!valid(result)) return error(result.message);
        return saved(result,result.data->notified?"书目已关联，到书通知已发送。":"书目已关联，实体册上架后将通知读者。");
    } else if(op=="desk") {
        Id selected=id;
        std::optional<QString> barcode;
        if(!code.isEmpty()) barcode=code;
        const bool requestNo=query.contains(QRegularExpression("^RE-[0-9]+$",QRegularExpression::CaseInsensitiveOption));
        const bool readerOnly=query.startsWith("读者:");
        if(!selected && !query.isEmpty() && !requestNo && !readerOnly) {
            auto matches=s->findCirculationBooks(query,page,10);
            if(!valid(matches)) return error(matches.message);
            if(matches.data->total==1 && matches.data->books.size()==1) {
                selected=matches.data->books.front().bookId;
                barcode=matches.data->matchedBarcode;
            } else if(matches.data->total) {
                for(const auto &b:matches.data->books) rows<<book(b);
                out["choosing"]=true;
                out["total"]=matches.data->total;
            }
        }
        if(selected) {
            auto result=s->getCirculationDesk(selected,barcode,DeskTab(qBound(0,tab,2)),page,10);
            if(!valid(result)) return error(result.message);
            const auto &d=*result.data;
            out["book"]=book(d.book);
            out["code"]=d.barcode.value_or(QString());
            out["counts"]=List{d.checkoutCount,d.checkinCount,d.overdueCount};
            out["onsite"]=d.canBorrowOnsite;
            out["reason"]=d.reason;
            out["total"]=d.total;
            for(const auto &r:d.items)
                rows<<Map{{"id",r.loanId.value_or(r.reservationId.value_or(0))},{"name",r.readerName},
                    {"account",r.accountNo},{"code",r.barcode},{"late",r.overdue},
                    {"start",stamp(r.reservationId?r.allocatedAt:r.borrowedAt)},
                    {"end",stamp(r.reservationId?r.expiresAt:r.dueAt)}};
        } else if(!out.contains("choosing")) {
            if(!host->database_ || !host->database_->isOpen()) return error("数据库尚未连接");
            QSqlQuery q(*host->database_);
            QString holds=" FROM 预约信息表 r JOIN 读者信息表 u ON u.读者ID=r.读者ID "
                          "JOIN 图书信息表 b ON b.书目ID=r.书目ID "
                          "WHERE r.预约状态='待取书' AND r.取书截止时间>CURRENT_TIMESTAMP";
            QString loans=" FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码=l.实体书ID "
                          "JOIN 读者信息表 u ON u.读者ID=l.读者ID JOIN 图书信息表 b ON b.书目ID=c.书目ID "
                          "WHERE l.实际归还时间 IS NULL";
            List holdArgs,loanArgs;
            if(requestNo) {
                holds+=" AND r.预约ID=?";
                holdArgs<<query.mid(3);
                loans+=" AND 1=0";
            } else if(!query.isEmpty()) {
                const QString term=readerOnly?query.mid(3).trimmed():query;
                if(term.isEmpty()) return error("请输入读者姓名或学工号");
                const QString filter=" AND (INSTR(u.姓名,?)>0 OR u.学号或工号=?)";
                holds+=filter;
                loans+=filter;
                holdArgs<<term<<term;
                loanArgs=holdArgs;
            }
            auto run=[&](const QString &sql,const List &params){
                if(!q.prepare(sql)) return false;
                for(const auto &v:params) q.addBindValue(v);
                return q.exec();
            };
            if(!run("SELECT (SELECT COUNT(*)"+holds+"),COUNT(*),"
                    "COUNT(CASE WHEN l.应还时间<CURRENT_TIMESTAMP THEN 1 END)"+loans,holdArgs+loanArgs)
               || !q.next()) return error("统计借还记录失败，请重试。");
            const List counts{q.value(0).toInt(),q.value(1).toInt(),q.value(2).toInt()};
            q.finish();
            const int index=qBound(0,tab,2),total=counts[index].toInt();
            const int current=qMin(page,qMax(1,(total+9)/10));
            out["counts"]=counts;
            out["total"]=total;
            out["page"]=current;
            QString sql="SELECT b.书目ID,b.书名,u.姓名,u.学号或工号,";
            if(index==0) {
                sql+="r.预约ID,r.名额分配时间,r.取书截止时间,'',0"+holds+" ORDER BY r.取书截止时间,r.预约ID";
            } else {
                if(index==2) loans+=" AND l.应还时间<CURRENT_TIMESTAMP";
                sql+="l.借阅ID,l.借出时间,l.应还时间,l.实体书ID,l.应还时间<CURRENT_TIMESTAMP"+loans+" ORDER BY l.应还时间,l.借阅ID";
            }
            if(!run(sql+" LIMIT 10 OFFSET ?",(index?loanArgs:holdArgs)+List{(current-1)*10}))
                return error("读取借还记录失败，请重试。");
            while(q.next()) rows<<Map{{"bookId",q.value(0)},{"title",q.value(1)},{"name",q.value(2)},
                {"account",q.value(3).toString()},{"id",q.value(4)},{"start",q.value(5).toDateTime().toString("yyyy.MM.dd  HH:mm")},
                {"end",q.value(6).toDateTime().toString("yyyy.MM.dd  HH:mm")},{"code",q.value(7).toString()},{"late",q.value(8).toBool()}};
        }
    } else if(op=="catalog") {
        auto result=s->searchBooks(query,page,20);
        if(!valid(result)) return error(result.message);
        for(const auto &b:result.data->items) rows<<book(b);
        out["total"]=result.data->total;
    } else if(op=="copies") {
        auto detail=s->getBookDetail(id);
        if(!valid(detail)) return error(detail.message);
        auto b=book(*detail.data);
        b["isbn"]=detail.data->isbn;
        b["synopsis"]=detail.data->synopsis;
        out["book"]=b;
        auto result=s->listCopies(id);
        if(!valid(result)) return error(result.message);
        for(const auto &c:*result.data) rows<<copyRow(c);
    } else if(op=="shelf") {
        auto result=s->listPendingShelving(query);
        if(!valid(result)) return error(result.message);
        for(const auto &c:*result.data) rows<<copyRow(c);
    } else if(op=="records") {
        LoanFilter filter;
        filter.accountNo=account;
        filter.title=query;
        filter.barcode=code;
        filter.scope=LoanScope(qBound(0,tab,3));
        auto result=s->searchLoans(filter);
        if(!valid(result)) return error(result.message);
        for(const auto &l:*result.data) rows<<loanRow(l);
    } else if(op=="readers") {
        auto result=s->searchReaders(query);
        if(!valid(result)) return error(result.message);
        for(const auto &r:*result.data)
            rows<<Map{{"id",r.readerId},{"name",r.name},{"account",r.accountNo},{"type",r.readerType},{"status",r.accountStatus}};
    } else if(op=="readerInfo") {
        auto result=s->findCounterReader(account);
        if(!result.data) return error(result.message);
        const auto &r=*result.data;
        out["summary"]=QString("%1  ·  %2  ·  %3\n在借 %4 / %5 册    借期 %6 天\n%7")
            .arg(r.readerName,r.readerType,r.accountStatus).arg(r.borrowed).arg(r.limit).arg(r.days)
            .arg(r.reason.isEmpty()?QString("暂无借阅限制"):r.reason);
        out["restricted"]=r.unresolvedOverdue>0;
        out["summary"]=out["summary"].toString()+QString("\n待解除的逾期限制    %1 条").arg(r.unresolvedOverdue);
        return out;
    } else if(op=="previewBorrow" || op=="checkout") {
        if(!id || account.isEmpty() || code.isEmpty()) return error("请输入读者账号和实体条码。");
        auto reader=s->findCounterReader(account);
        if(!reader.data) return error(reader.message);
        const auto &r=*reader.data;
        if(r.accountStatus!="正常" || r.restriction!=Error::None)
            return error(r.reason.isEmpty()?QString("该账号当前不可借阅。"):r.reason);
        const Id reservation=args.value("reservation").toUInt();
        if(reservation) {
            auto res=s->getReservationDetail(reservation);
            if(!valid(res)) return error(res.message);
            if(res.data->bookId!=id || res.data->readerId!=r.readerId || res.data->status!="待取书")
                return error("预约已变化，请刷新后重新核对。");
        }
        auto copies=s->listCopies(id);
        if(!valid(copies)) return error(copies.message);
        bool available=false;
        for(const auto &c:*copies.data) if(c.barcode==code && c.status=="在架") available=true;
        if(!available) return error("实体条码与当前书目不匹配，或该册不在架。");
        if(op=="previewBorrow")
            return {{"summary",QString("%1（%2） · %3\n在借 %4 / %5 册    借期 %6 天\n实体条码    %7")
                .arg(r.readerName,r.accountNo,r.readerType).arg(r.borrowed).arg(r.limit).arg(r.days).arg(code)}};
        const std::optional<Id> expected=reservation?std::optional<Id>(reservation):std::nullopt;
        auto result=s->borrowAtCounter(account,code,id,expected);
        if(!valid(result)) return error(result.message);
        return saved(result,QString("已借出《%1》 · 应还 %2").arg(result.data->title,stamp(result.data->dueAt)));
    } else if(op=="checkin") {
        auto loan=s->findOpenLoanByBarcode(code);
        if(!valid(loan)) return error(loan.message);
        if(loan.data->loanId!=id || loan.data->accountNo!=account) return error("借阅记录已变化，请重新扫描。");
        return saved(s->returnAtCounter(code,id),"归还成功，实体册已进入待上架清单。");
    } else if(op=="remind") {
        return saved(s->sendOverdueReminder(id),"已发送逾期站内提醒。");
    } else if(op=="registerCopy") {
        return saved(s->registerCopy(id,code,field("location")),"实体册登记成功，请确认上架。");
    } else if(op=="shelve" || op=="remove") {
        return op=="remove"?saved(s->removeCopyFromShelf(code),"实体册已下架。"):saved(s->shelveCopy(code),"实体册已上架。");
    } else if(op=="createBook" || op=="editBook") {
        BookForm b;
        b.title=field("title"); b.author=field("author"); b.category=field("category");
        b.publisher=field("publisher"); b.englishTitle=field("english"); b.isbn=field("isbn");
        b.coverPath=field("cover"); b.synopsis=field("synopsis");
        if(!field("year").isEmpty()) b.publicationYear=field("year").toInt();
        if(!field("pages").isEmpty()) b.pageCount=field("pages").toInt();
        auto result=op=="createBook"?s->addBook(b):s->updateBook(id,b);
        if(!valid(result)) return error(result.message);
        return {{"id",result.data->bookId},{"message","书目已保存。"}};
    } else if(op=="registerReader") {
        return saved(s->registerReader(account,field("name"),field("type"),args.value("password").toString()),"读者已登记。");
    } else if(op=="editReader" || op=="changeStatus") {
        auto old=args.value("original").toMap();
        ReaderIdentity before{id,account,old.value("name").toString(),old.value("status").toString(),old.value("type").toString()};
        return saved(s->updateReader(before,field("name"),field("type"),field("status")),"读者资料已更新。");
    } else if(op=="lift") {
        auto result=s->liftBorrowRestriction(id);
        if(!valid(result)) return error(result.message);
        if(!*result.data) return error("当前没有待解除的逾期限制，请关闭窗口并刷新读者资料。");
        return saved(result,QString("已解除 %1 条逾期限制。账号启停状态未改变。").arg(*result.data));
    } else return error("当前操作不可用。");
    out["items"]=rows;
    if(!out.contains("total")) out["total"]=rows.size();
    return out;
}
