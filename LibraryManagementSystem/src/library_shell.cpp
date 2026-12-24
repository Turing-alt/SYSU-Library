#include "main_window.h"
#include "reader_scene.h"
#include "library_visuals.h"
#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QSignalBlocker>

namespace {
enum Page { Home, Catalog, Requests, Activity, Shelf, Counter, Records, Collection };
struct Section { QString name, english; Page page; };
const QList<Section> readerSections{
    {"总览","Overview",Home},{"图书检索","Search",Catalog},{"分类浏览","Browse",Collection},
    {"我的借阅","My Loans",Activity},{"预约与排队","Reservations",Requests},
    {"推荐阅读","Recommended",Collection},{"公告与资讯","Notices",Collection},{"个人中心","Profile",Collection}
};
const QList<Section> staffSections{
    {"工作台","Dashboard",Home},{"借还办理","Circulation",Counter},{"馆藏管理","Collections",Catalog},
    {"待上架","Shelving",Shelf},{"记录查询","Records",Records}
};
QLabel *label(const QString &text, const char *name)
{
    auto *l = new QLabel(text);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText);
    return l;
}
QPushButton *button(const QString &text, const char *name = "link")
{
    auto *b = new QPushButton(text);
    b->setObjectName(name);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QWidget *rule()
{
    auto *line = new QWidget;
    line->setObjectName("rule");
    line->setFixedHeight(1);
    return line;
}
QScrollArea *scrollPanel(QWidget *widget)
{
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidget(widget);
    return area;
}
}

void MainWindow::buildShell()
{
    auto *root = new QVBoxLayout(centralWidget());
    root->setContentsMargins(0,0,0,0);
    root->setSpacing(0);
    screens_ = new QStackedWidget;
    root->addWidget(screens_,1);
    auto *bottom = new QHBoxLayout;
    bottom->setContentsMargins(22,5,20,9);
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setObjectName("status");
    feedback_->clear();
    bottom->addWidget(feedback_,1);
    settings_ = button("数据库连接");
    bottom->addWidget(settings_);
    auto *theme = button({},"theme");
    theme->setFixedSize(40,40);
    bottom->addWidget(theme);
    auto *footer = new QWidget;
    footer->setLayout(bottom);
    root->addWidget(footer);
    auto setTheme = [theme](bool light) {
        applyLibraryTheme(light);
        theme->setText(light ? "☾" : "☀");
        theme->setToolTip(light ? "切换至暗色模式" : "切换至亮色模式");
        theme->setAccessibleName(theme->toolTip());
    };
    setTheme(QSettings().value("light",false).toBool());
    connect(theme,&QPushButton::clicked,this,[setTheme] {
        const bool light = !QSettings().value("light",false).toBool();
        QSettings().setValue("light",light);
        setTheme(light);
    });

    welcome_ = createAtrium();
    screens_->addWidget(welcome_);
    auto *entrance = new QVBoxLayout(welcome_);
    entrance->addStretch();
    entrance->addWidget(label("SYSU    /    LIBRARY","small"),0,Qt::AlignCenter);
    entrance->addSpacing(22);
    entrance->addWidget(label("图书管理系统","hero"),0,Qt::AlignCenter);
    entrance->addSpacing(34);
    auto *roles = new QHBoxLayout;
    roles->addStretch();
    for (int i=0; i<2; ++i) {
        if (i) roles->addWidget(label("│","small"));
        auto *choice = button(i ? "管理员" : "读者","role");
        roles->addWidget(choice);
        connect(choice,&QPushButton::clicked,this,[this,i] {
            role_->setCurrentIndex(i);
            loginHeading_->setText(i ? "管理员登录" : "读者登录");
            password_->clear();
            password_->setEchoMode(QLineEdit::Password);
            account_->clear();
            feedback_->clear();
            if (service_) { readerScene_->signIn(); return; }
            screens_->setCurrentWidget(setup_);
            databasePassword_->setFocus();
        });
    }
    roles->addStretch();
    entrance->addLayout(roles);
    entrance->addStretch();

    loginButton_->setObjectName("primary");
    connectButton_->setObjectName("primary");
    auto *reveal = new QCheckBox("显示密码", loginGroup_);
    static_cast<QVBoxLayout *>(loginGroup_->layout())->insertWidget(1,reveal);
    connect(reveal,&QCheckBox::toggled,this,[this](bool show) {
        password_->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(screens_,&QStackedWidget::currentChanged,this,[reveal]{ reveal->setChecked(false); });
    connect(password_,&QLineEdit::textChanged,this,[reveal](const QString &s){ if (s.isEmpty()) reveal->setChecked(false); });
    auto formScreen = [&](QGroupBox *group, QLabel *title, const QString &subtitle) {
        auto *frame = new QWidget;
        auto *box = new QVBoxLayout(frame);
        box->setContentsMargins(40,22,40,22);
        auto *back = button("←   返回身份选择");
        box->addWidget(back,0,Qt::AlignLeft);
        connect(back,&QPushButton::clicked,this,[this] {
            password_->clear();
            databasePassword_->clear();
            feedback_->clear();
            screens_->setCurrentWidget(welcome_);
        });
        box->addStretch();
        auto *panel = new QWidget;
        panel->setFixedWidth(470);
        auto *column = new QVBoxLayout(panel);
        column->setSpacing(14);
        column->addWidget(title);
        column->addWidget(label(subtitle,"small"));
        column->addWidget(rule());
        group->layout()->setContentsMargins(0,10,0,0);
        group->layout()->setSpacing(18);
        column->addWidget(group);
        box->addWidget(panel,0,Qt::AlignHCenter);
        box->addStretch();
        auto *area = scrollPanel(frame);
        screens_->addWidget(area);
        return area;
    };
    loginHeading_ = label("读者登录","heading");
    credentials_ = formScreen(loginGroup_,loginHeading_,"SYSU LIBRARY   /   SIGN IN");
    setup_ = formScreen(connectionGroup_,label("连接图书馆","heading"),"DATABASE   /   CONNECTION");
    connect(databasePassword_,&QLineEdit::returnPressed,connectButton_,&QPushButton::click);
    connect(settings_,&QPushButton::clicked,this,[this] {
        password_->clear();
        screens_->setCurrentWidget(setup_);
        if (!service_) databasePassword_->setFocus();
    });
    connect(disconnectButton_,&QPushButton::clicked,this,[this]{ screens_->setCurrentWidget(welcome_); });

    workspace_ = new QWidget;
    screens_->addWidget(workspace_);
    readerScene_ = new ReaderScene(this,theme);
    screens_->addWidget(readerScene_);
    connect(screens_,&QStackedWidget::currentChanged,this,[this,footer]{
        footer->setVisible(screens_->currentWidget()!=readerScene_);
    });
    auto *desk = new QHBoxLayout(workspace_);
    desk->setContentsMargins(0,0,0,0);
    desk->setSpacing(0);
    auto *rail = new QWidget;
    rail->setObjectName("rail");
    rail->setFixedWidth(232);
    auto *side = new QVBoxLayout(rail);
    side->setContentsMargins(0,32,0,8);
    side->setSpacing(6);
    side->addWidget(label("SYSU LIBRARY","brand"),0,Qt::AlignHCenter);
    side->addWidget(label("中山大学图书馆数字系统","small"),0,Qt::AlignHCenter);
    side->addSpacing(20);
    auto *links = new QWidget;
    auto *nav = new QVBoxLayout(links);
    nav->setContentsMargins(0,0,0,0);
    nav->setSpacing(2);
    for (int i=0;i<readerSections.size();++i) {
        auto *item = button({},"nav");
        item->setMinimumHeight(56);
        menu_.append(item);
        item->setCheckable(true);
        nav->addWidget(item);
        connect(item,&QPushButton::clicked,this,[this,i]{navigate(i);});
    }
    readersButton_->setObjectName("nav");
    readersButton_->setText("06    读者管理\n          Readers");
    readersButton_->setMinimumHeight(56);
    nav->addWidget(readersButton_);
    nav->addStretch();
    side->addWidget(scrollPanel(links),1);
    identity_->setWordWrap(true);
    identity_->setTextFormat(Qt::PlainText);
    identity_->setAlignment(Qt::AlignCenter);
    identity_->setObjectName("status");
    side->addWidget(identity_);
    logoutButton_->setObjectName("link");
    logoutButton_->setText("退出登录    /    SIGN OUT");
    side->addWidget(logoutButton_);
    side->addWidget(label(QDate::currentDate().toString("yyyy  .  MM  .  dd"),"small"),0,Qt::AlignCenter);
    desk->addWidget(rail);
    auto *body = new QWidget;
    auto *content = new QVBoxLayout(body);
    content->setContentsMargins(34,30,34,20);
    content->setSpacing(12);
    pageEnglish_ = label({},"small");
    pageTitle_ = label({},"heading");
    content->addWidget(pageTitle_);
    content->addWidget(pageEnglish_);
    content->addWidget(rule());
    pages_ = new QStackedWidget;
    content->addWidget(pages_,1);
    desk->addWidget(body,1);

    auto *home = new QWidget;
    auto *split = new QHBoxLayout(home);
    split->setContentsMargins(0,0,0,0);
    split->setSpacing(24);
    split->addWidget(createGlobe(),4);
    auto *cards = new QVBoxLayout;
    cards->setSpacing(16);
    cards->addStretch();
    motto_ = label({},"motto");
    motto_->setWordWrap(true);
    tagline_ = label({},"small");
    cards->addWidget(motto_);
    cards->addWidget(tagline_);
    cards->addSpacing(14);
    auto *find = new QHBoxLayout;
    homeSearch_ = new QLineEdit;
    homeSearch_->setObjectName("search");
    homeSearch_->setPlaceholderText("搜索书名、作者或实体条码…");
    auto *go = button("→","primary");
    go->setAccessibleName("检索图书");
    find->addWidget(homeSearch_,1);
    find->addWidget(go);
    cards->addLayout(find);
    connect(homeSearch_,&QLineEdit::returnPressed,go,&QPushButton::click);
    connect(go,&QPushButton::clicked,this,[this] {
        keyword_->setText(homeSearch_->text());
        navigate(service_->session()->role == library::Role::Admin ? 2 : 1);
    });
    cards->addSpacing(12);
    homeSummary_ = label({},"summary");
    homeSummary_->setWordWrap(true);
    cards->addWidget(homeSummary_);
    homeLink_ = button({},"primary");
    cards->addWidget(homeLink_);
    cards->addWidget(rule());
    featured_ = label({},"feature");
    featured_->setWordWrap(true);
    cards->addWidget(featured_);
    featureLink_ = button({});
    cards->addWidget(featureLink_,0,Qt::AlignLeft);
    cards->addStretch();
    split->addLayout(cards,5);
    connect(homeLink_,&QPushButton::clicked,this,[this]{ navigate(service_->session()->role == library::Role::Admin ? 1 : 3); });
    connect(featureLink_,&QPushButton::clicked,this,[this]{
        if (service_->session()->role == library::Role::Admin) navigate(3);
        else if (featuredId_) openBook(featuredId_);
    });
    pages_->addWidget(scrollPanel(home));
    for (auto *group : {catalogGroup_,requestsGroup_,readerLoansGroup_,adminShelfGroup_,counterGroup_,adminLoansGroup_}) {
        group->layout()->setContentsMargins(0,12,0,0);
        group->layout()->setSpacing(16);
        pages_->addWidget(scrollPanel(group));
    }
    for (auto *b : {searchButton_,bookActionButton_,confirmCounterButton_,shelveButton_,searchLoansButton_,addBookButton_})
        b->setObjectName("primary");
    keyword_->setObjectName("search");
    searchButton_->setText("检索   /   SEARCH");

    auto *collectionPage = new QWidget;
    auto *column = new QVBoxLayout(collectionPage);
    column->setContentsMargins(0,12,0,0);
    categories_ = new QComboBox;
    column->addWidget(categories_);
    auto *pair = new QSplitter;
    collection_ = new QListWidget(pair);
    collectionDetail_ = new QPlainTextEdit(pair);
    collectionDetail_->setReadOnly(true);
    column->addWidget(pair,1);
    collectionLink_ = button("查看馆藏   →","primary");
    column->addWidget(collectionLink_,0,Qt::AlignRight);
    pages_->addWidget(scrollPanel(collectionPage));
    connect(collection_,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item){
        collectionDetail_->setPlainText(item ? item->data(Qt::UserRole+1).toString() : QString());
        collectionLink_->setEnabled(item && item->data(Qt::UserRole).toUInt());
    });
    connect(collectionLink_,&QPushButton::clicked,this,[this]{
        if (auto *item = collection_->currentItem()) openBook(item->data(Qt::UserRole).toUInt());
    });
    connect(categories_,&QComboBox::currentIndexChanged,this,[this](int index){
        collection_->setCurrentRow(-1);
        for (int i=0; i<collection_->count(); ++i) {
            auto *row = collection_->item(i);
            row->setHidden(index>0 && row->data(Qt::UserRole+2).toString()!=categories_->currentText());
            if (!row->isHidden() && collection_->currentRow()<0) collection_->setCurrentRow(i);
        }
    });
}

void MainWindow::syncShell()
{
    bool logged = service_ && service_->session();
    settings_->setVisible(!logged);
    settings_->setText(service_ ? "连接设置" : "数据库连接");
    if (!logged && (screens_->currentWidget()==workspace_ || (!service_ && screens_->currentWidget()==readerScene_)))
        screens_->setCurrentWidget(welcome_);
}

void MainWindow::showEntry()
{
    if (service_) { readerScene_->signIn(); return; }
    screens_->setCurrentWidget(credentials_);
    loginHeading_->setText(role_->currentIndex() ? "管理员登录" : "读者登录");
    account_->setFocus();
}

void MainWindow::enterWorkspace()
{
    const bool staff = service_->session()->role == library::Role::Admin;
    const auto &sections = staff ? staffSections : readerSections;
    for (int i=0;i<menu_.size();++i) {
        auto *b = menu_.at(i);
        b->setVisible(i<sections.size());
        if (i<sections.size())
            b->setText(QString("%1    %2\n          %3").arg(i+1,2,10,QChar('0')).arg(sections[i].name,sections[i].english));
    }
    homeSearch_->clear();
    keyword_->clear();
    for (auto *field : {loansAccount_,loansTitle_,loansBarcode_,shelfKeyword_}) field->clear();
    loansScope_->setCurrentIndex(0);
    activityFilter_->setCurrentIndex(0);
    collection_->clear();
    collectionDetail_->clear();
    readerScene_->start();
}

void MainWindow::navigate(int index)
{
    if (!service_ || !service_->session()) return;
    const bool staff = service_->session()->role == library::Role::Admin;
    const auto &sections = staff ? staffSections : readerSections;
    if (index<0 || index>=sections.size()) return;
    const auto &section = sections[index];
    for (int i=0;i<menu_.size();++i) menu_[i]->setChecked(i==index);
    pageTitle_->setText(section.name);
    pageEnglish_->setText(section.english.toUpper());
    feedback_->clear();
    if (!staff && (section.page==Home || section.page==Catalog)) {
        readerScene_->start(section.page==Catalog);
        return;
    }
    screens_->setCurrentWidget(workspace_);
    pages_->setCurrentIndex(section.page);
    switch (section.page) {
    case Home: refreshHome(); break;
    case Catalog: search(); keyword_->setFocus(); break;
    case Requests: refreshMyRequests(); break;
    case Activity: refreshReaderActivity(); break;
    case Shelf: refreshPendingShelving(); break;
    case Counter: clearCounterPreview(); counterAccount_->setFocus(); break;
    case Records: refreshAdminLoans(); break;
    case Collection: loadCollection(index); break;
    }
}

void MainWindow::refreshHome()
{
    featuredId_ = 0;
    const bool staff = service_->session()->role == library::Role::Admin;
    motto_->setText(staff ? "让每一次借还，\n都有清晰的记录。" : "在知识的坐标中，\n与下一本书相遇。");
    tagline_->setText(staff ? "LIBRARY STAFF WORKSPACE." : "MEET THE WORLD ANEW.");
    homeLink_->setText(staff ? "借还办理    /    CIRCULATION" : "查看借阅    /    MY LOANS");
    featureLink_->setText(staff ? "查看待上架清单   →" : "查看馆藏   →");
    featureLink_->show();
    if (staff) {
        homeSummary_->setText("扫描实体条码，办理柜台借出与归还。");
        auto pending = service_->listPendingShelving();
        featured_->setText(pending.data ? QString("待上架  ·  %1 册").arg(pending.data->size()) : pending.message);
    } else {
        refreshReaderActivity();
        homeSummary_->setText(loanSummary_->text());
        auto books = service_->getRecommendedBooks(1);
        if (books.data && !books.data->isEmpty()) {
            const auto &b = books.data->first();
            featuredId_ = b.bookId;
            featured_->setText(QString("推荐阅读   /   FEATURED\n\n《%1》\n%2   ·   可借 %3 册")
                .arg(b.title,b.author).arg(b.inventory.available));
        } else {
            featured_->setText(books.data ? "暂无推荐图书" : books.message);
            featureLink_->hide();
        }
    }
}

void MainWindow::openBook(library::Id id)
{
    readerScene_->open(id);
}

void MainWindow::loadCollection(int index)
{
    collection_->clear();
    collectionDetail_->clear();
    collectionLink_->setVisible(index==2 || index==5);
    collectionLink_->setEnabled(false);
    categories_->setVisible(index==2);
    const QSignalBlocker block(categories_);
    categories_->clear();
    auto add = [this](const QString &text, const QString &detail, library::Id id=0) {
        auto *row = new QListWidgetItem(text,collection_);
        row->setData(Qt::UserRole,id);
        row->setData(Qt::UserRole+1,detail);
        return row;
    };
    if (index==6) {
        auto notices = service_->listAnnouncements();
        if (!notices.data) { setFeedback(notices.message,true); return; }
        for (const auto &n : *notices.data)
            add(n.title,n.title+"\n"+n.publishedAt.toString("yyyy-MM-dd")+"   "+n.publisherName+"\n\n"+n.body);
    } else if (index==7) {
        auto summary = service_->getMyLoanSummary();
        const auto &r = *service_->session();
        add("个人资料",r.name+"   ·   "+r.readerType+"\n"+account_->text()+"\n\n"+
            (summary.data ? QString("在借 %1 / %2 册\n待取书 %3 册\n逾期 %4 册")
                .arg(summary.data->borrowedCount).arg(summary.data->borrowLimit)
                .arg(summary.data->pendingPickupCount).arg(summary.data->overdueCount) : summary.message));
        auto messages = service_->getMyMessages();
        if (!messages.data) setFeedback(messages.message,true);
        else for (const auto &m : *messages.data)
            add(m.type+"  ·  "+m.title,m.title+"\n"+m.sentAt.toString("yyyy-MM-dd HH:mm")+"\n\n"+m.body);
    } else {
        QList<library::BookCard> books;
        if (index==2) {
            categories_->addItem("全部分类");
            for (int page=1; ; ++page) {
                auto result = service_->searchBooks("",page,100);
                if (!result.data) { setFeedback(result.message,true); return; }
                books.append(result.data->items);
                if (result.data->items.isEmpty() || quint64(books.size())>=result.data->total) break;
            }
        } else {
            auto result = service_->getRecommendedBooks(12);
            if (!result.data) { setFeedback(result.message,true); return; }
            books = *result.data;
        }
        for (const auto &b : books) {
            const QString category = b.category.isEmpty() ? QString("未分类") : b.category;
            if (categories_->findText(category)<0) categories_->addItem(category);
            auto *row = add(b.title+"\n"+b.author+"   ·   "+category,
                QString("《%1》\n%2\n\n%3\n%4\n\n可借 %5 册   /   总藏 %6 册")
                    .arg(b.title,b.author,b.publisher,category).arg(b.inventory.available).arg(b.inventory.total), b.bookId);
            row->setData(Qt::UserRole+2,category);
        }
    }
    if (collection_->count()) collection_->setCurrentRow(0);
    else collectionDetail_->setPlainText("暂无内容。");
}
