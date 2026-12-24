#include "main_window.h"
#include "reader_scene.h"
#include <QStackedWidget>

#include <QComboBox>
#include <QDialog>
#include <QMap>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

#include <QAction>
#include <QPainter>
namespace {
void addPasswordEye(QLineEdit *field)
{
    auto *eye = field->addAction(QIcon(), QLineEdit::TrailingPosition);
    eye->setCheckable(true);
    auto refresh = [field, eye](bool shown) {
        field->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
        eye->setToolTip(shown ? "隐藏密码" : "显示密码");
        QPixmap icon(48,48);
        icon.fill(Qt::transparent);
        QPainter p(&icon);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#888888"),3));
        p.drawEllipse(3,11,42,26);
        p.drawEllipse(17,17,14,14);
        if (!shown) p.drawLine(6,6,42,42);
        p.end();
        eye->setIcon(QIcon(icon));
    };
    QObject::connect(eye,&QAction::toggled,field,refresh);
    QObject::connect(field,&QLineEdit::textChanged,eye,[eye](const QString &s){if(s.isEmpty()) eye->setChecked(false);});
    refresh(false);
}
QString displayTime(const QDateTime &value)
{
    return value.isValid() ? value.toString("yyyy-MM-dd HH:mm") : "未记录";
}

bool confirmAction(QWidget *parent, const QString &title, const QString &message,
                   const QString &confirmText)
{
    static const QMap<QString,QString> captions{
        {"确认借阅申请","BORROW REQUEST"}, {"确认加入排队","JOIN WAITLIST"},
        {"确认上架","SHELVE COPY"}, {"确认柜台借出","CHECK OUT"},
        {"确认柜台归还","CHECK IN"}, {"确认取消预约","CANCEL RESERVATION"},
        {"确认取消排队","LEAVE WAITLIST"}
    };
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setFixedWidth(490);
    auto *box = new QVBoxLayout(&dialog);
    box->setContentsMargins(30,30,30,28);
    box->setSpacing(10);
    auto *heading = new QLabel(title);
    heading->setObjectName("heading");
    box->addWidget(heading);
    auto *sub = new QLabel(captions.value(title,"CONFIRMATION"));
    sub->setObjectName("small");
    box->addWidget(sub);
    box->addSpacing(15);
    auto *body = new QLabel(message);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    box->addWidget(body);
    box->addSpacing(20);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(0);
    auto *back = new QPushButton("返回  /  BACK");
    auto *confirm = new QPushButton(confirmText+"  /  CONFIRM");
    confirm->setObjectName("primary");
    back->setDefault(true);
    confirm->setAutoDefault(false);
    actions->addWidget(back,1);
    actions->addWidget(confirm,1);
    box->addLayout(actions);
    QObject::connect(back,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(confirm,&QPushButton::clicked,&dialog,&QDialog::accept);
    return dialog.exec() == QDialog::Accepted;
}
}

MainWindow::MainWindow()
{
    setWindowTitle("SYSU LIBRARY · 中山大学图书馆");
    resize(1280, 820);
    setMinimumSize(940, 640);
    auto *central = new QWidget(this);
    setCentralWidget(central);
    connectionGroup_ = new QGroupBox(central);
    connectionGroup_->setMinimumHeight(255);
    auto *connectionLayout = new QVBoxLayout(connectionGroup_);
    auto *connectionForm = new QFormLayout;
    host_ = new QLineEdit("127.0.0.1", connectionGroup_);
    port_ = new QSpinBox(connectionGroup_);
    port_->setRange(1, 65535);
    port_->setValue(3306);
    databaseName_ = new QLineEdit("图书馆管理系统", connectionGroup_);
    databaseUser_ = new QLineEdit("root", connectionGroup_);
    databasePassword_ = new QLineEdit(connectionGroup_);
    addPasswordEye(databasePassword_);
    databasePassword_->setPlaceholderText("输入本机 MySQL 密码；不会保存");
    connectionForm->addRow("主机", host_);
    connectionForm->addRow("端口", port_);
    connectionForm->addRow("数据库", databaseName_);
    connectionForm->addRow("数据库用户", databaseUser_);
    connectionForm->addRow("数据库密码", databasePassword_);
    connectionLayout->addLayout(connectionForm);
    auto *connectionActions = new QHBoxLayout;
    connectButton_ = new QPushButton("连接数据库", connectionGroup_);
    disconnectButton_ = new QPushButton("断开", connectionGroup_);
    driverStatus_ = new QLabel(connectionGroup_);
    driverStatus_->setWordWrap(true);
    connectionActions->addWidget(connectButton_);
    connectionActions->addWidget(disconnectButton_);
    connectionActions->addWidget(driverStatus_, 1);
    connectionLayout->addLayout(connectionActions);

    loginGroup_ = new QGroupBox(central);
    loginGroup_->setMinimumHeight(180);
    auto *loginLayout = new QVBoxLayout(loginGroup_);
    auto *loginForm = new QFormLayout;
    role_ = new QComboBox(loginGroup_);
    role_->addItems({"读者", "管理员"});
    account_ = new QLineEdit(loginGroup_);
    account_->setPlaceholderText("学号或工号");
    password_ = new QLineEdit(loginGroup_);
    addPasswordEye(password_);
    role_->hide();
    loginForm->addRow("账号", account_);
    loginForm->addRow("密码", password_);
    loginLayout->addLayout(loginForm);
    auto *loginActions = new QHBoxLayout;
    loginButton_ = new QPushButton("登录    /    SIGN IN", loginGroup_);
    logoutButton_ = new QPushButton("退出登录", loginGroup_);
    identity_ = new QLabel("未登录", loginGroup_);
    loginActions->addWidget(loginButton_);


    readersButton_ = new QPushButton("读者管理", loginGroup_);

    connect(readersButton_, &QPushButton::clicked, this, &MainWindow::manageReaders);
    loginLayout->addLayout(loginActions);

    catalogGroup_ = new QGroupBox(central);
    catalogGroup_->setMinimumHeight(220);
    auto *catalogLayout = new QVBoxLayout(catalogGroup_);
    auto *searchBar = new QHBoxLayout;
    keyword_ = new QLineEdit(catalogGroup_);
    keyword_->setPlaceholderText("书名、作者、书目编号或实体条码；留空浏览");
    searchButton_ = new QPushButton("检索", catalogGroup_);
    searchBar->addWidget(keyword_, 1);
    searchBar->addWidget(searchButton_);
    catalogLayout->addLayout(searchBar);
    auto *splitter = new QSplitter(Qt::Horizontal, catalogGroup_);
    results_ = new QListWidget(splitter);
    detail_ = new QPlainTextEdit(splitter);
    detail_->setReadOnly(true);
    detail_->setPlaceholderText("选择一本书，查看数据库中的实际资料和库存");
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    catalogLayout->addWidget(splitter, 1);
    auto *paging = new QHBoxLayout;
    auto *prev = new QPushButton("上一页");
    auto *next = new QPushButton("下一页");
    auto *count = new QLabel;
    paging->addWidget(count);
    paging->addStretch();
    paging->addWidget(prev);
    paging->addWidget(next);
    catalogLayout->addLayout(paging);
    catalogCount_ = count;
    catalogPrev_ = prev;
    catalogNext_ = next;
    connect(prev, &QPushButton::clicked, this, [this]{ search(catalogPage_ - 1); });
    connect(next, &QPushButton::clicked, this, [this]{ search(catalogPage_ + 1); });
    connect(keyword_, &QLineEdit::textEdited, this, [this]{
        catalogPrev_->setEnabled(false);
        catalogNext_->setEnabled(false);
    });
    auto *bookActionRow = new QHBoxLayout;
    bookActionButton_ = new QPushButton("选择图书后查看可办理事项", catalogGroup_);
    bookActionHint_ = new QLabel(catalogGroup_);
    bookActionHint_->setWordWrap(true);
    bookActionRow->addWidget(bookActionButton_);
    bookActionRow->addWidget(bookActionHint_, 1);
    addBookButton_ = new QPushButton("新增书目", catalogGroup_);
    editBookButton_ = new QPushButton("编辑书目", catalogGroup_);
    copiesButton_ = new QPushButton("管理实体册", catalogGroup_);
    for (auto *button : {addBookButton_, editBookButton_, copiesButton_})
        bookActionRow->addWidget(button);
    connect(addBookButton_, &QPushButton::clicked, this, [this] { editCatalogBook(true); });
    connect(editBookButton_, &QPushButton::clicked, this, [this] { editCatalogBook(false); });
    connect(copiesButton_, &QPushButton::clicked, this, &MainWindow::manageCopies);
    catalogLayout->addLayout(bookActionRow);

    requestsGroup_ = new QGroupBox(central);
    requestsGroup_->setMinimumHeight(250);
    auto *requestsLayout = new QVBoxLayout(requestsGroup_);
    auto *requestsActions = new QHBoxLayout;
    refreshRequestsButton_ = new QPushButton("刷新我的记录", requestsGroup_);
    cancelRequestButton_ = new QPushButton("取消选中记录", requestsGroup_);
    requestsActions->addWidget(refreshRequestsButton_);
    requestsActions->addWidget(cancelRequestButton_);
    requestsActions->addStretch();
    requestsLayout->addLayout(requestsActions);
    auto *requestsSplitter = new QSplitter(Qt::Horizontal, requestsGroup_);
    requests_ = new QListWidget(requestsSplitter);
    requestDetail_ = new QPlainTextEdit(requestsSplitter);
    requestDetail_->setReadOnly(true);
    requestDetail_->setPlaceholderText("选中预约或排队记录，查看数据库中的最新状态");
    requestsSplitter->setStretchFactor(0, 2);
    requestsSplitter->setStretchFactor(1, 3);
    requestsLayout->addWidget(requestsSplitter, 1);

    readerLoansGroup_ = new QGroupBox(central);
    readerLoansGroup_->setMinimumHeight(260);
    auto *loansLayout = new QVBoxLayout(readerLoansGroup_);
    loanSummary_ = new QLabel("登录后读取借阅额度和状态", readerLoansGroup_);
    loansLayout->addWidget(loanSummary_);
    auto *activityControls = new QHBoxLayout;
    activityFilter_ = new QComboBox(readerLoansGroup_);
    activityFilter_->addItems({"全部", "待取书", "借阅中", "已逾期", "已归还"});
    refreshActivityButton_ = new QPushButton("刷新借阅记录", readerLoansGroup_);
    previousActivityButton_ = new QPushButton("上一页", readerLoansGroup_);
    nextActivityButton_ = new QPushButton("下一页", readerLoansGroup_);
    activityPageLabel_ = new QLabel("第 1 页", readerLoansGroup_);
    activityControls->addWidget(activityFilter_);
    activityControls->addWidget(refreshActivityButton_);
    activityControls->addStretch();
    activityControls->addWidget(previousActivityButton_);
    activityControls->addWidget(activityPageLabel_);
    activityControls->addWidget(nextActivityButton_);
    loansLayout->addLayout(activityControls);
    auto *activitySplitter = new QSplitter(Qt::Horizontal, readerLoansGroup_);
    activityRows_ = new QListWidget(activitySplitter);
    activityDetail_ = new QPlainTextEdit(activitySplitter);
    activityDetail_->setReadOnly(true);
    activityDetail_->setPlaceholderText("选中一条记录查看真实借阅时间、条码和状态");
    activitySplitter->setStretchFactor(0, 2);
    activitySplitter->setStretchFactor(1, 3);
    loansLayout->addWidget(activitySplitter, 1);

    adminShelfGroup_ = new QGroupBox(central);
    adminShelfGroup_->setMinimumHeight(260);
    auto *shelfLayout = new QVBoxLayout(adminShelfGroup_);
    auto *shelfControls = new QHBoxLayout;
    shelfKeyword_ = new QLineEdit(adminShelfGroup_);
    shelfKeyword_->setPlaceholderText("按书名或完整条码筛选；留空查看全部待上架实体册");
    refreshShelfButton_ = new QPushButton("刷新待上架", adminShelfGroup_);
    shelveButton_ = new QPushButton("确认上架选中实体册", adminShelfGroup_);
    shelfControls->addWidget(shelfKeyword_, 1);
    shelfControls->addWidget(refreshShelfButton_);
    shelfControls->addWidget(shelveButton_);
    shelfLayout->addLayout(shelfControls);
    auto *shelfSplitter = new QSplitter(Qt::Horizontal, adminShelfGroup_);
    pendingCopies_ = new QListWidget(shelfSplitter);
    pendingCopyDetail_ = new QPlainTextEdit(shelfSplitter);
    pendingCopyDetail_->setReadOnly(true);
    pendingCopyDetail_->setPlaceholderText("选中待上架实体册，核对条码、位置与来源后再确认");
    shelfSplitter->setStretchFactor(0, 2);
    shelfSplitter->setStretchFactor(1, 3);
    shelfLayout->addWidget(shelfSplitter, 1);

    counterGroup_ = new QGroupBox(central);
    counterGroup_->setMinimumHeight(280);
    auto *counterLayout = new QVBoxLayout(counterGroup_);
    auto *counterForm = new QFormLayout;
    counterAccount_ = new QLineEdit(counterGroup_);
    counterAccount_->setPlaceholderText("借出时填写读者学号或工号；归还时可留空");
    counterBarcode_ = new QLineEdit(counterGroup_);
    counterBarcode_->setPlaceholderText("扫描或输入实体书唯一条码");
    counterForm->addRow("读者账号", counterAccount_);
    counterForm->addRow("实体条码", counterBarcode_);
    counterLayout->addLayout(counterForm);
    auto *counterActions = new QHBoxLayout;
    previewBorrowButton_ = new QPushButton("核对借出", counterGroup_);
    previewReturnButton_ = new QPushButton("核对归还", counterGroup_);
    confirmCounterButton_ = new QPushButton("确认办理", counterGroup_);
    counterActions->addWidget(previewBorrowButton_);
    counterActions->addWidget(previewReturnButton_);
    counterActions->addStretch();
    counterActions->addWidget(confirmCounterButton_);
    counterLayout->addLayout(counterActions);
    counterPreview_ = new QPlainTextEdit(counterGroup_);
    counterPreview_->setReadOnly(true);
    counterPreview_->setPlaceholderText("先核对读者、实体条码和借还状态，再确认办理");
    counterLayout->addWidget(counterPreview_, 1);

    adminLoansGroup_ = new QGroupBox(central);
    adminLoansGroup_->setMinimumHeight(290);
    auto *adminLoansLayout = new QVBoxLayout(adminLoansGroup_);
    auto *loanFilters = new QHBoxLayout;
    loansAccount_ = new QLineEdit(adminLoansGroup_);
    loansAccount_->setPlaceholderText("读者学号 / 工号");
    loansTitle_ = new QLineEdit(adminLoansGroup_);
    loansTitle_->setPlaceholderText("书名关键词");
    loansBarcode_ = new QLineEdit(adminLoansGroup_);
    loansBarcode_->setPlaceholderText("实体条码");
    loansScope_ = new QComboBox(adminLoansGroup_);
    loansScope_->addItems({"全部", "未归还", "已逾期", "已归还"});
    searchLoansButton_ = new QPushButton("查询借阅记录", adminLoansGroup_);
    loanFilters->addWidget(loansAccount_, 2);
    loanFilters->addWidget(loansTitle_, 2);
    loanFilters->addWidget(loansBarcode_, 2);
    loanFilters->addWidget(loansScope_);
    loanFilters->addWidget(searchLoansButton_);
    adminLoansLayout->addLayout(loanFilters);
    auto *loanSplitter = new QSplitter(Qt::Horizontal, adminLoansGroup_);
    adminLoanRows_ = new QListWidget(loanSplitter);
    adminLoanDetail_ = new QPlainTextEdit(loanSplitter);
    adminLoanDetail_->setReadOnly(true);
    adminLoanDetail_->setPlaceholderText("查询后选择一条借阅记录查看详情");
    loanSplitter->setStretchFactor(0, 2);
    loanSplitter->setStretchFactor(1, 3);
    adminLoansLayout->addWidget(loanSplitter, 1);

    feedback_ = new QLabel("先连接数据库，再用读者或管理员账号登录。", central);
    feedback_->setWordWrap(true);
    buildShell();

    connect(connectButton_, &QPushButton::clicked, this, [this] { connectDatabase(); });
    connect(disconnectButton_, &QPushButton::clicked, this, [this] { disconnectDatabase(); });
    connect(loginButton_, &QPushButton::clicked, this, [this] { login(); });
    connect(logoutButton_, &QPushButton::clicked, this, [this] { logout(); });
    connect(searchButton_, &QPushButton::clicked, this, [this] { search(); });
    connect(keyword_, &QLineEdit::returnPressed, this, [this] { search(); });
    connect(password_, &QLineEdit::returnPressed, this, [this] { login(); });
    connect(results_, &QListWidget::currentItemChanged, this, &MainWindow::showDetail);
    connect(bookActionButton_, &QPushButton::clicked, this, [this] { performBookAction(); });
    connect(refreshRequestsButton_, &QPushButton::clicked, this, [this] { refreshMyRequests(); });
    connect(requests_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { showRequest(item); });
    connect(cancelRequestButton_, &QPushButton::clicked, this, [this] { cancelSelectedRequest(); });
    connect(activityFilter_, &QComboBox::currentIndexChanged, this, [this](int) {
        activityPage_ = 1;
        refreshReaderActivity();
    });
    connect(refreshActivityButton_, &QPushButton::clicked, this, [this] { refreshReaderActivity(); });
    connect(previousActivityButton_, &QPushButton::clicked, this, [this] {
        if (activityPage_ > 1) { --activityPage_; refreshReaderActivity(); }
    });
    connect(nextActivityButton_, &QPushButton::clicked, this, [this] {
        if (static_cast<quint64>(activityPage_) * 10 < activityTotal_) {
            ++activityPage_;
            refreshReaderActivity();
        }
    });
    connect(activityRows_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { showActivity(item); });
    connect(refreshShelfButton_, &QPushButton::clicked, this, [this] { refreshPendingShelving(); });
    connect(shelfKeyword_, &QLineEdit::returnPressed, this, [this] { refreshPendingShelving(); });
    connect(pendingCopies_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { showPendingCopy(item); });
    connect(shelveButton_, &QPushButton::clicked, this, [this] { shelveSelectedCopy(); });
    connect(counterAccount_, &QLineEdit::textChanged, this, [this] { clearCounterPreview(); });
    connect(counterBarcode_, &QLineEdit::textChanged, this, [this] { clearCounterPreview(); });
    connect(previewBorrowButton_, &QPushButton::clicked, this, [this] { previewCounterBorrow(); });
    connect(previewReturnButton_, &QPushButton::clicked, this, [this] { previewCounterReturn(); });
    connect(confirmCounterButton_, &QPushButton::clicked, this, [this] { confirmCounterAction(); });
    connect(searchLoansButton_, &QPushButton::clicked, this, [this] { refreshAdminLoans(); });
    for (auto *field : {loansAccount_, loansTitle_, loansBarcode_})
        connect(field, &QLineEdit::returnPressed, this, [this] { refreshAdminLoans(); });
    connect(adminLoanRows_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { showAdminLoan(item); });
    connect(role_, &QComboBox::currentIndexChanged, this, [this](int index) {
        account_->setPlaceholderText(index == 0 ? "学号或工号" : "管理员编号（数字）");
        account_->clear();
    });

    driverStatus_->setText(QSqlDatabase::isDriverAvailable("QMYSQL")
        ? "QMYSQL 驱动已就绪" : "未找到 QMYSQL 驱动");
    updateControls();
}

MainWindow::~MainWindow()
{
    disconnectDatabase();
}

void MainWindow::connectDatabase()
{
    library::DbConfig config;
    config.host = host_->text().trimmed();
    config.port = port_->value();
    config.database = databaseName_->text().trimmed();
    config.user = databaseUser_->text().trimmed();
    config.password = databasePassword_->text();

    connectButton_->setEnabled(false);
    auto result = library::openDatabase(config);
    if (result.code != library::Error::None || !result.data) {
        driverStatus_->setText(result.message.isEmpty() ? "数据库连接失败" : result.message);
        driverStatus_->setStyleSheet("color: #ff857d;");
        setFeedback(result.message.isEmpty() ? "数据库连接失败" : result.message, true);
        updateControls();
        return;
    }
    database_.emplace(*result.data);
    connectionName_ = database_->connectionName();
    service_ = std::make_unique<library::LibraryService>(*database_);
    databasePassword_->clear();
    driverStatus_->setText("数据库已连接");
    driverStatus_->setStyleSheet("");
    setFeedback("已连接图书馆，请登录。");
    updateControls();
    showEntry();
}

void MainWindow::disconnectDatabase()
{
    service_.reset();
    database_.reset();
    if (!connectionName_.isEmpty()) {
        QSqlDatabase::removeDatabase(connectionName_);
        connectionName_.clear();
    }
    if (results_) results_->clear();
    if (detail_) detail_->clear();
    currentBook_.reset();
    myRequests_ = {};
    selectedRequestId_ = 0;
    selectedRequestKind_ = -1;
    if (requests_) requests_->clear();
    if (requestDetail_) requestDetail_->clear();
    if (activityRows_) activityRows_->clear();
    if (activityDetail_) activityDetail_->clear();
    if (loanSummary_) loanSummary_->setText("登录后读取借阅额度和状态");
    activityData_.clear();
    activityPage_ = 1;
    activityTotal_ = 0;
    if (pendingCopies_) pendingCopies_->clear();
    if (pendingCopyDetail_) pendingCopyDetail_->clear();
    pendingCopyData_.clear();
    selectedBarcode_.clear();
    if (counterAccount_) counterAccount_->clear();
    if (counterBarcode_) counterBarcode_->clear();
    clearCounterPreview();
    if (adminLoanRows_) adminLoanRows_->clear();
    if (adminLoanDetail_) adminLoanDetail_->clear();
    adminLoanData_.clear();
    if (identity_) identity_->setText("未登录");
    if (password_) password_->clear();
    if (connectionGroup_) {
        driverStatus_->setText(QSqlDatabase::isDriverAvailable("QMYSQL")
            ? "QMYSQL 驱动已就绪" : "未找到 QMYSQL 驱动");
        driverStatus_->setStyleSheet("");
        setFeedback("数据库已断开。可重新连接。 ");
        updateControls();
    }
}

void MainWindow::login()
{
    if (!service_) return;
    const QString account = account_->text().trimmed();
    const QString password = password_->text();
    if (account.isEmpty() || password.isEmpty()) {
        setFeedback("请输入业务账号和密码。", true);
        return;
    }
    library::Result<library::Session> result;
    if (role_->currentIndex() == 0) {
        result = service_->loginReader(account, password);
    } else {
        bool valid = false;
        const auto id = account.toUInt(&valid);
        if (!valid || id == 0) {
            setFeedback("管理员编号应为正整数。", true);
            return;
        }
        result = service_->loginAdmin(id, password);
    }
    password_->clear();
    if (result.code != library::Error::None || !result.data) {
        setFeedback(result.message.isEmpty() ? "登录失败" : result.message, true);
        identity_->setText("未登录");
        results_->clear();
        detail_->clear();
        currentBook_.reset();
        requests_->clear();
        requestDetail_->clear();
        activityRows_->clear();
        activityDetail_->clear();
        pendingCopies_->clear();
        pendingCopyDetail_->clear();
        clearCounterPreview();
        adminLoanRows_->clear();
        adminLoanDetail_->clear();
        adminLoanData_.clear();
        updateControls();
        return;
    }
    identity_->setText(QString("已登录：%1（%2）").arg(result.data->name,
        result.data->role == library::Role::Reader ? "读者" : "管理员"));
    feedback_->clear();
    updateControls();
    if (result.data->role == library::Role::Reader) {
        refreshMyRequests();
    }
    enterWorkspace();
}

void MainWindow::logout()
{
    if (!service_) return;
    service_->logout();
    identity_->setText("未登录");
    password_->clear();
    results_->clear();
    detail_->clear();
    currentBook_.reset();
    myRequests_ = {};
    requests_->clear();
    requestDetail_->clear();
    selectedRequestId_ = 0;
    selectedRequestKind_ = -1;
    activityRows_->clear();
    activityDetail_->clear();
    loanSummary_->setText("登录后读取借阅额度和状态");
    activityData_.clear();
    activityPage_ = 1;
    activityTotal_ = 0;
    pendingCopies_->clear();
    pendingCopyDetail_->clear();
    pendingCopyData_.clear();
    selectedBarcode_.clear();
    counterAccount_->clear();
    counterBarcode_->clear();
    clearCounterPreview();
    adminLoanRows_->clear();
    adminLoanDetail_->clear();
    adminLoanData_.clear();
    account_->clear();
    setFeedback("已退出登录。");
    updateControls();
    showEntry();
}

void MainWindow::search(int page)
{
    if (!service_ || !service_->session()) return;
    searchButton_->setEnabled(false);
    catalogPage_ = qMax(1,page);
    catalogPrev_->setEnabled(false);
    catalogNext_->setEnabled(false);
    catalogCount_->clear();
    auto result = service_->searchBooks(keyword_->text().trimmed(), catalogPage_, 20);
    results_->clear();
    detail_->clear();
    currentBook_.reset();
    updateBookAction();
    if (result.code != library::Error::None || !result.data) {
        setFeedback(result.message.isEmpty() ? "检索失败" : result.message, true);
        searchButton_->setEnabled(true);
        return;
    }
    for (const auto &book : result.data->items) {
        auto *item = new QListWidgetItem(
            QString("%2\n%3   ·   #%1   ·   可借 %4 / %5")
                .arg(book.bookId).arg(book.title, book.author)
                .arg(book.inventory.available)
                .arg(book.inventory.total), results_);
        item->setData(Qt::UserRole, book.bookId);
    }
    catalogPrev_->setEnabled(catalogPage_ > 1);
    catalogNext_->setEnabled(quint64(catalogPage_)*20 < result.data->total);
    catalogCount_->setText(QString("第 %1 页    /    共 %2 条").arg(catalogPage_).arg(result.data->total));
    if (results_->count()) results_->setCurrentRow(0);
    else detail_->setPlainText("没有匹配的图书，请尝试其他关键词。");
    searchButton_->setEnabled(true);
}

void MainWindow::showDetail(QListWidgetItem *item)
{
    if (!service_ || !item) return;
    const auto id = item->data(Qt::UserRole).toUInt();
    auto result = service_->getBookDetail(id);
    if (result.code != library::Error::None || !result.data) {
        detail_->clear();
        currentBook_.reset();
        updateBookAction();
        setFeedback(result.message.isEmpty() ? "读取图书详情失败" : result.message, true);
        return;
    }
    const auto &book = *result.data;
    currentBook_ = book;
    const QString info = QString(
        "%1\n书目编号：%2\n\n作者：%3\n出版社：%4\n分类：%5\nISBN：%6\n\n"
        "可借：%7 册\n已预订：%8 册\n待上架或已下架：%9 册\n已借出：%10 册\n\n简介：\n%11")
        .arg(book.title).arg(book.bookId).arg(book.author,
             book.publisher.isEmpty() ? "未录入" : book.publisher,
             book.category.isEmpty() ? "未录入" : book.category,
             book.isbn.isEmpty() ? "未录入" : book.isbn)
        .arg(book.inventory.available)
        .arg(book.inventory.reserved)
        .arg(book.inventory.unshelved)
        .arg(book.inventory.borrowed)
        .arg(book.synopsis.isEmpty() ? "未录入" : book.synopsis);
    detail_->setPlainText(info);
    updateBookAction();
    feedback_->clear();
}

void MainWindow::updateBookAction()
{
    if (!bookActionButton_) return;
    const bool admin = service_ && service_->session()
        && service_->session()->role == library::Role::Admin;
    for (auto *button : {addBookButton_, editBookButton_, copiesButton_})
        button->setVisible(admin);
    editBookButton_->setEnabled(admin && currentBook_.has_value());
    copiesButton_->setEnabled(admin && currentBook_.has_value());
    const bool reader = service_ && service_->session()
        && service_->session()->role == library::Role::Reader;
    bookActionButton_->setVisible(reader);
    bookActionHint_->setVisible(reader);
    bookActionButton_->setEnabled(reader && currentBook_.has_value());
    if (!reader || !currentBook_) {
        bookActionButton_->setText("选择图书后查看可办理事项");
        bookActionHint_->clear();
        return;
    }
    if (currentBook_->action != library::BookAction::ViewReceipt) {
        for (const auto &queue : myRequests_.queues) {
            if (queue.bookId == currentBook_->bookId && queue.status == "排队中") {
                bookActionButton_->setText("已在排队中");
                bookActionButton_->setEnabled(false);
                bookActionHint_->setText("请在下方“我的预约与排队”查看当前顺位。");
                return;
            }
        }
    }
    switch (currentBook_->action) {
    case library::BookAction::Reserve:
        bookActionButton_->setText("申请借阅 · 暂留 2 小时");
        bookActionHint_->setText("取书时由自助机或馆员核销，预约本身不等于借出。");
        break;
    case library::BookAction::ViewReceipt:
        bookActionButton_->setText("查看我的预约回执");
        bookActionHint_->setText("这本书已有本人有效预约。");
        break;
    case library::BookAction::JoinWaitlist:
        bookActionButton_->setText("无可借名额 · 加入排队");
        bookActionHint_->setText("排队不占库存；取得名额后会转为待取书预约。");
        break;
    case library::BookAction::PurchaseRequest:
        bookActionButton_->setText("荐购入口待接入");
        bookActionButton_->setEnabled(false);
        bookActionHint_->setText("当前书目没有登记实体册，暂不能预约或排队。");
        break;
    case library::BookAction::None:
        bookActionButton_->setText("当前不可申请");
        bookActionButton_->setEnabled(false);
        bookActionHint_->setText(currentBook_->unavailableReason);
        break;
    }
}

void MainWindow::performBookAction()
{
    if (!service_ || !currentBook_ || !service_->session()
        || service_->session()->role != library::Role::Reader) return;
    const auto bookId = currentBook_->bookId;
    auto fresh = service_->getBookDetail(bookId);
    if (fresh.code != library::Error::None || !fresh.data) {
        setFeedback(fresh.message.isEmpty() ? "无法刷新图书状态" : fresh.message, true);
        return;
    }
    currentBook_ = *fresh.data;
    updateBookAction();
    switch (fresh.data->action) {
    case library::BookAction::Reserve:
        if (confirmAction(this, "确认借阅申请",
                QString("申请《%1》后将暂留 1 册，保留 2 小时。\n请在截止前到馆取书。")
                    .arg(fresh.data->title), "确认申请"))
            submitReservation(bookId);
        break;
    case library::BookAction::ViewReceipt:
        refreshMyRequests();
        for (int i = 0; i < requests_->count(); ++i) {
            auto *row = requests_->item(i);
            if (row->data(Qt::UserRole + 1).toInt() == 0
                && row->data(Qt::UserRole).toUInt() == fresh.data->reservationId.value_or(0)) {
                requests_->setCurrentItem(row);
                showRequest(row);
                if (!requestDetail_->toPlainText().isEmpty())
                    QMessageBox::information(this, "我的预约回执", requestDetail_->toPlainText());
                break;
            }
        }
        break;
    case library::BookAction::JoinWaitlist: {
        if (!confirmAction(this, "确认加入排队",
                QString("《%1》当前没有可借名额。加入排队后，取得名额才会转为待取书预约。")
                    .arg(fresh.data->title), "加入排队"))
            break;
        bookActionButton_->setEnabled(false);
        auto joined = service_->joinWaitlist(bookId);
        if (joined.code == library::Error::StockAvailable) {
            if (confirmAction(this, "已有可借名额",
                    "库存刚刚发生变化，是否立即预约？", "立即预约")) {
                submitReservation(bookId);
                break;
            }
            refreshMyRequests();
            refreshCurrentBook();
            setFeedback("库存已变化，请按最新状态决定是否申请。", true);
        } else if (joined.code == library::Error::None && joined.data) {
            QMessageBox::information(this, "排队成功",
                QString("已加入《%1》的排队，当前顺位：%2。")
                    .arg(joined.data->title)
                    .arg(joined.data->position.value_or(0)));
            refreshMyRequests();
            refreshCurrentBook();
            setFeedback("已加入排队。取得预约后请在截止前取书。");
        } else {
            refreshMyRequests();
            refreshCurrentBook();
            const QString message = joined.message.isEmpty() ? "加入排队失败" : joined.message;
            setFeedback(message, true);
            QMessageBox::warning(this, "未能加入排队", message);
        }
        break;
    }
    case library::BookAction::PurchaseRequest:
        setFeedback("此书目尚无实体册。荐购功能将在后续页面接入。", true);
        break;
    case library::BookAction::None:
        setFeedback(fresh.data->unavailableReason.isEmpty()
            ? "当前不可申请" : fresh.data->unavailableReason, true);
        break;
    }
}

void MainWindow::submitReservation(library::Id bookId)
{
    bookActionButton_->setEnabled(false);
    auto result = service_->reserveBook(bookId);
    if ((result.code == library::Error::None
         || result.code == library::Error::DuplicateRequest) && result.data) {
        const auto &receipt = *result.data;
        QMessageBox::information(this,
            result.code == library::Error::None ? "申请已受理" : "已有预约",
            QString("《%1》\n预约编号：%2\n状态：%3\n取书截止：%4")
                .arg(receipt.title).arg(receipt.reservationId)
                .arg(receipt.status, displayTime(receipt.expiresAt)));
    }
    refreshMyRequests();
    refreshReaderActivity();
    refreshCurrentBook();
    const QString message = result.code == library::Error::None && result.data
        ? "预约成功；到馆取书后才会形成正式借阅。"
        : result.message.isEmpty() ? "申请未完成，请刷新后重试。" : result.message;
    setFeedback(message,
        result.code != library::Error::None && result.code != library::Error::DuplicateRequest);
    if (result.code == library::Error::DuplicateRequest && !result.data)
        QMessageBox::information(this, "已有申请", message);
    if (result.code != library::Error::None && result.code != library::Error::DuplicateRequest)
        QMessageBox::warning(this, "申请未完成", message);
}

void MainWindow::refreshCurrentBook()
{
    if (screens_->currentWidget()==readerScene_) return; // ReaderScene reloads the detail after the action.
    if (!currentBook_) return;
    const auto bookId = currentBook_->bookId;
    search(catalogPage_);
    for (int i = 0; i < results_->count(); ++i) {
        auto *row = results_->item(i);
        if (row->data(Qt::UserRole).toUInt() == bookId) {
            results_->setCurrentItem(row);
            return;
        }
    }
}

void MainWindow::refreshMyRequests()
{
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Reader) return;
    auto result = service_->getMyReservations();
    requests_->clear();
    requestDetail_->clear();
    selectedRequestId_ = 0;
    selectedRequestKind_ = -1;
    selectedRequestStatus_.clear();
    cancelRequestButton_->setEnabled(false);
    if (result.code != library::Error::None || !result.data) {
        myRequests_ = {};
        setFeedback(result.message.isEmpty() ? "读取我的预约失败" : result.message, true);
        return;
    }
    myRequests_ = *result.data;
    for (const auto &receipt : myRequests_.reservations) {
        auto *row = new QListWidgetItem(
            QString("预约 #%1 · %2 · %3")
                .arg(receipt.reservationId).arg(receipt.title, receipt.status), requests_);
        row->setData(Qt::UserRole, receipt.reservationId);
        row->setData(Qt::UserRole + 1, 0);
    }
    for (const auto &queue : myRequests_.queues) {
        auto *row = new QListWidgetItem(
            QString("排队 #%1 · %2 · %3")
                .arg(queue.queueId).arg(queue.title, queue.status), requests_);
        row->setData(Qt::UserRole, queue.queueId);
        row->setData(Qt::UserRole + 1, 1);
    }
    if (requests_->count() == 0) requestDetail_->setPlainText("暂无预约或排队记录。");
    updateBookAction();
}

void MainWindow::showRequest(QListWidgetItem *item)
{
    if (!service_ || !item) return;
    selectedRequestId_ = item->data(Qt::UserRole).toUInt();
    selectedRequestKind_ = item->data(Qt::UserRole + 1).toInt();
    selectedRequestStatus_.clear();
    selectedRequestTitle_.clear();
    cancelRequestButton_->setEnabled(false);
    if (selectedRequestKind_ == 0) {
        auto result = service_->getMyReservationReceipt(selectedRequestId_);
        if (result.code != library::Error::None || !result.data) {
            requestDetail_->clear();
            setFeedback(result.message.isEmpty() ? "读取回执失败" : result.message, true);
            return;
        }
        const auto &receipt = *result.data;
        selectedRequestTitle_ = receipt.title;
        selectedRequestStatus_ = receipt.status;
        requestDetail_->setPlainText(QString(
            "《%1》\n预约编号：%2\n状态：%3\n分配时间：%4\n取书截止：%5\n\n"
            "待取书时请到自助机或柜台核销。核销后才算正式借阅。")
            .arg(receipt.title).arg(receipt.reservationId).arg(receipt.status,
                displayTime(receipt.allocatedAt), displayTime(receipt.expiresAt)));
        cancelRequestButton_->setEnabled(receipt.status == "待取书"
            && receipt.expiresAt > QDateTime::currentDateTime());
    } else {
        for (const auto &queue : myRequests_.queues) {
            if (queue.queueId != selectedRequestId_) continue;
            selectedRequestTitle_ = queue.title;
            selectedRequestStatus_ = queue.status;
            requestDetail_->setPlainText(QString(
                "《%1》\n排队编号：%2\n状态：%3\n入队时间：%4\n当前顺位：%5%6")
                .arg(queue.title).arg(queue.queueId).arg(queue.status,
                    displayTime(queue.joinedAt),
                    queue.position ? QString::number(*queue.position) : "—",
                    queue.reservationId
                        ? QString("\n已转预约：#%1，请在预约列表查看回执。")
                              .arg(*queue.reservationId) : QString()));
            cancelRequestButton_->setEnabled(queue.status == "排队中");
            break;
        }
    }
}

void MainWindow::cancelSelectedRequest()
{
    if (!service_ || !selectedRequestId_ || selectedRequestKind_ < 0
        || (selectedRequestKind_ == 0 ? selectedRequestStatus_ != "待取书"
                                      : selectedRequestStatus_ != "排队中")) return;
    const QString kind = selectedRequestKind_ == 0 ? "预约" : "排队";
    if (!confirmAction(this, QString("确认取消%1").arg(kind),
            QString("确认取消《%1》的%2记录 #%3？")
                .arg(selectedRequestTitle_, kind).arg(selectedRequestId_), "确认取消"))
        return;
    cancelRequestButton_->setEnabled(false);
    QString message;
    bool success = false;
    if (selectedRequestKind_ == 0) {
        auto result = service_->cancelReservation(selectedRequestId_);
        success = result.code == library::Error::None && result.data
            && result.data->status == "已取消";
        message = success ? "预约已取消。名额将按数据库规则分配。" : result.message;
        if (!success && message.isEmpty()) message = "预约状态已变化，请刷新后查看。";
    } else {
        auto result = service_->cancelWaitlist(selectedRequestId_);
        success = result.code == library::Error::None && result.data
            && result.data->status == "已取消";
        message = success ? "已退出排队。" : result.message;
        if (!success && message.isEmpty()) message = "排队状态已变化，请刷新后查看。";
    }
    refreshMyRequests();
    refreshReaderActivity();
    refreshCurrentBook();
    setFeedback(message, !success);
    if (success) QMessageBox::information(this, "办理完成", message);
    else QMessageBox::warning(this, "取消未完成", message);
}

void MainWindow::refreshReaderActivity()
{
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Reader) return;
    const auto summary = service_->getMyLoanSummary();
    if (summary.code == library::Error::None && summary.data) {
        loanSummary_->setText(QString("当前在借 %1 / 上限 %2 · 已逾期 %3 · 待取书 %4")
            .arg(summary.data->borrowedCount).arg(summary.data->borrowLimit)
            .arg(summary.data->overdueCount).arg(summary.data->pendingPickupCount));
    } else {
        loanSummary_->setText(summary.message.isEmpty() ? "借阅摘要读取失败" : summary.message);
    }

    static const library::ActivityTab tabs[] = {
        library::ActivityTab::All, library::ActivityTab::Pending,
        library::ActivityTab::OnLoan, library::ActivityTab::Overdue,
        library::ActivityTab::Returned
    };
    const auto tab = tabs[qBound(0, activityFilter_->currentIndex(), 4)];
    auto page = service_->getMyActivity(tab, activityPage_, 10);
    if (page.code == library::Error::None && page.data && activityPage_ > 1
        && page.data->items.isEmpty() && page.data->total > 0) {
        activityPage_ = static_cast<int>((page.data->total + 9) / 10);
        page = service_->getMyActivity(tab, activityPage_, 10);
    }
    activityRows_->clear();
    activityDetail_->clear();
    activityData_.clear();
    if (page.code != library::Error::None || !page.data) {
        activityTotal_ = 0;
        const QString message = page.message.isEmpty() ? "读取借阅记录失败" : page.message;
        activityDetail_->setPlainText(message);
        setFeedback(message, true);
    } else {
        activityTotal_ = page.data->total;
        activityData_ = page.data->items;
        for (int i = 0; i < activityData_.size(); ++i) {
            const auto &row = activityData_.at(i);
            auto *item = new QListWidgetItem(
                QString("%1 #%2 · %3 · %4")
                    .arg(row.recordKind == library::RecordKind::Loan ? "借阅" : "预约")
                    .arg(row.recordId).arg(row.title, row.status), activityRows_);
            item->setData(Qt::UserRole, i);
        }
        if (activityData_.isEmpty()) activityDetail_->setPlainText("当前筛选下暂无借阅记录。");
    }
    activityPageLabel_->setText(QString("第 %1 页 · 共 %2 条")
        .arg(activityPage_).arg(activityTotal_));
    previousActivityButton_->setEnabled(activityPage_ > 1);
    nextActivityButton_->setEnabled(static_cast<quint64>(activityPage_) * 10 < activityTotal_);
}

void MainWindow::showActivity(QListWidgetItem *item)
{
    if (!item) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= activityData_.size()) return;
    const auto &row = activityData_.at(index);
    if (row.recordKind == library::RecordKind::Reservation) {
        activityDetail_->setPlainText(QString(
            "《%1》\n预约编号：%2\n状态：%3\n分配时间：%4\n取书截止：%5\n\n"
            "这是待取书名额，完成自助机或柜台核销后才形成借阅。")
            .arg(row.title).arg(row.recordId).arg(row.status,
                displayTime(row.allocatedAt), displayTime(row.expiresAt)));
    } else {
        activityDetail_->setPlainText(QString(
            "《%1》\n借阅编号：%2\n实体条码：%3\n状态：%4\n借出时间：%5\n应还时间：%6\n"
            "实际归还：%7\n续借次数：%8")
            .arg(row.title).arg(row.recordId).arg(row.barcode, row.status,
                displayTime(row.borrowedAt), displayTime(row.dueAt),
                displayTime(row.returnedAt)).arg(row.renewalCount));
    }
}

void MainWindow::refreshPendingShelving()
{
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Admin) return;
    auto result = service_->listPendingShelving(shelfKeyword_->text().trimmed());
    pendingCopies_->clear();
    pendingCopyDetail_->clear();
    pendingCopyData_.clear();
    selectedBarcode_.clear();
    shelveButton_->setEnabled(false);
    if (result.code != library::Error::None || !result.data) {
        const QString message = result.message.isEmpty() ? "读取待上架清单失败" : result.message;
        pendingCopyDetail_->setPlainText(message);
        setFeedback(message, true);
        return;
    }
    pendingCopyData_ = *result.data;
    for (int i = 0; i < pendingCopyData_.size(); ++i) {
        const auto &copy = pendingCopyData_.at(i);
        auto *item = new QListWidgetItem(
            QString("%1 · %2 · 来源：%3")
                .arg(copy.title, copy.barcode, copy.pendingSource), pendingCopies_);
        item->setData(Qt::UserRole, i);
    }
    if (pendingCopyData_.isEmpty()) pendingCopyDetail_->setPlainText("当前没有待上架实体册。");
}

void MainWindow::showPendingCopy(QListWidgetItem *item)
{
    if (!item) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= pendingCopyData_.size()) return;
    const auto &copy = pendingCopyData_.at(index);
    selectedBarcode_ = copy.barcode;
    pendingCopyDetail_->setPlainText(QString(
        "《%1》\n实体条码：%2\n馆藏位置：%3\n状态：%4\n来源：%5\n进入待上架：%6")
        .arg(copy.title, copy.barcode, copy.location, copy.status,
            copy.pendingSource, displayTime(copy.statusAt)));
    shelveButton_->setEnabled(copy.status == "待上架");
}

void MainWindow::shelveSelectedCopy()
{
    if (!service_ || selectedBarcode_.isEmpty() || !service_->session()
        || service_->session()->role != library::Role::Admin) return;
    const auto code = selectedBarcode_;
    if (!confirmAction(this, "确认上架",
            QString("确认将实体册 %1 上架？\n请先核对书名、条码和馆藏位置。")
                .arg(code), "确认上架")) return;
    shelveButton_->setEnabled(false);
    auto result = service_->shelveCopy(code);
    refreshPendingShelving();
    refreshCurrentBook();
    if (result.code != library::Error::None || !result.data) {
        const QString message = result.message.isEmpty() ? "上架未完成，请刷新后重试" : result.message;
        setFeedback(message, true);
        QMessageBox::warning(this, "上架未完成", message);
        return;
    }
    const auto &inventory = result.data->inventory;
    const QString message = QString("%1 已上架。当前可借 %2 册、已预订 %3 册、待上架或下架 %4 册。")
        .arg(code).arg(inventory.available).arg(inventory.reserved).arg(inventory.unshelved);
    setFeedback(message);
    QMessageBox::information(this, "上架完成", message);
}

void MainWindow::clearCounterPreview()
{
    counterMode_ = CounterMode::None;
    verifiedAccount_.clear();
    verifiedBarcode_.clear();
    verifiedBookId_ = 0;
    verifiedLoanId_ = 0;
    if (counterPreview_) counterPreview_->clear();
    if (confirmCounterButton_) confirmCounterButton_->setEnabled(false);
}

void MainWindow::previewCounterBorrow()
{
    clearCounterPreview();
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Admin) return;
    const QString account = counterAccount_->text().trimmed();
    const QString barcode = counterBarcode_->text().trimmed();
    if (account.isEmpty() || barcode.isEmpty()) {
        setFeedback("借出前请输入读者学号或工号，以及实体书条码。", true);
        return;
    }
    auto reader = service_->findCounterReader(account);
    if (!reader.data) {
        setFeedback(reader.message.isEmpty() ? "未找到读者" : reader.message, true);
        return;
    }
    auto books = service_->findCirculationBooks(barcode);
    if (!books.data || !books.data->matchedBarcode || books.data->books.size() != 1) {
        setFeedback(books.message.isEmpty() ? "未找到对应的实体书条码" : books.message, true);
        return;
    }
    const auto &book = books.data->books.first();
    auto copies = service_->listCopies(book.bookId);
    if (!copies.data) {
        setFeedback(copies.message.isEmpty() ? "读取实体册状态失败" : copies.message, true);
        return;
    }
    auto found = std::find_if(copies.data->cbegin(), copies.data->cend(),
        [&barcode](const library::CopyInfo &copy) { return copy.barcode == barcode; });
    if (found == copies.data->cend()) {
        setFeedback("实体册已变化，请重新扫描条码。", true);
        return;
    }
    const auto &r = *reader.data;
    counterPreview_->setPlainText(QString(
        "待办理：柜台借出\n读者：%1（%2） · %3\n账号状态：%4\n当前在借：%5 / %6 册 · 借期 %7 天\n"
        "图书：《%8》 · 书目编号 %9\n实体条码：%10 · 状态：%11\n"
        "系统将在确认时重新校验借阅资格、预约与库存。%12")
        .arg(r.readerName, r.accountNo, r.readerType, r.accountStatus)
        .arg(r.borrowed).arg(r.limit).arg(r.days)
        .arg(book.title).arg(book.bookId).arg(barcode, found->status,
            r.reason.isEmpty() ? QString() : "\n当前限制：" + r.reason));
    if (r.accountStatus != "正常" || r.restriction != library::Error::None
        || found->status != "在架") {
        setFeedback(r.reason.isEmpty() ? "当前读者或实体册状态不允许借出。" : r.reason, true);
        return;
    }
    counterMode_ = CounterMode::Borrow;
    verifiedAccount_ = account;
    verifiedBarcode_ = barcode;
    verifiedBookId_ = book.bookId;
    confirmCounterButton_->setText("确认借出");
    confirmCounterButton_->setEnabled(true);
    setFeedback("核对完成。请确认实体册和读者本人一致。 ");
}

void MainWindow::previewCounterReturn()
{
    clearCounterPreview();
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Admin) return;
    const QString account = counterAccount_->text().trimmed();
    const QString barcode = counterBarcode_->text().trimmed();
    if (barcode.isEmpty()) {
        setFeedback("归还前请扫描或输入实体书条码。", true);
        return;
    }
    auto loan = service_->findOpenLoanByBarcode(barcode);
    if (!loan.data) {
        setFeedback(loan.message.isEmpty() ? "未找到该册的在借记录" : loan.message, true);
        return;
    }
    const auto &item = *loan.data;
    if (!account.isEmpty() && account != item.accountNo) {
        setFeedback("输入的读者账号与该册在借记录不一致。", true);
        return;
    }
    counterPreview_->setPlainText(QString(
        "待办理：柜台归还\n借阅编号：%1\n读者：%2（%3）\n"
        "图书：《%4》\n实体条码：%5\n借出时间：%6\n应还时间：%7\n%8"
        "确认后实体册将进入待上架清单。")
        .arg(item.loanId).arg(item.readerName, item.accountNo, item.title, item.barcode,
            displayTime(item.borrowedAt), displayTime(item.dueAt),
            item.overdue ? QString("已逾期；归还后仍可能需要管理员解除禁借。\n") : QString()));
    counterMode_ = CounterMode::Return;
    verifiedAccount_ = account;
    verifiedBarcode_ = barcode;
    verifiedLoanId_ = item.loanId;
    confirmCounterButton_->setText("确认归还");
    confirmCounterButton_->setEnabled(true);
    setFeedback("核对完成。请确认已收到这本实体书。 ");
}

void MainWindow::confirmCounterAction()
{
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Admin
        || counterMode_ == CounterMode::None) return;
    if (verifiedAccount_ != counterAccount_->text().trimmed()
        || verifiedBarcode_ != counterBarcode_->text().trimmed()) {
        clearCounterPreview();
        setFeedback("输入已变化，请重新核对。", true);
        return;
    }
    const bool borrowing = counterMode_ == CounterMode::Borrow;
    const QString barcode = verifiedBarcode_;
    if (!confirmAction(this, borrowing ? "确认柜台借出" : "确认柜台归还",
            borrowing ? QString("确认向 %1 借出实体册 %2？").arg(verifiedAccount_, barcode)
                      : QString("确认已收到实体册 %1，并将其转入待上架？").arg(barcode),
            borrowing ? "确认借出" : "确认归还")) return;
    confirmCounterButton_->setEnabled(false);
    QString message;
    if (borrowing) {
        auto result = service_->borrowAtCounter(verifiedAccount_, barcode, verifiedBookId_);
        if (!result.data) {
            message = result.message.isEmpty() ? "借出未完成，请重新核对" : result.message;
            clearCounterPreview();
            setFeedback(message, true);
            QMessageBox::warning(this, "借出未完成", message);
            return;
        }
        message = QString("借出成功：借阅 #%1 · 《%2》 · 条码 %3 · 应还 %4%5")
            .arg(result.data->loanId).arg(result.data->title, barcode,
                displayTime(result.data->dueAt),
                result.data->reservationId ? QString(" · 预约已核销") : QString());
    } else {
        auto result = service_->returnAtCounter(barcode, verifiedLoanId_);
        if (!result.data) {
            message = result.message.isEmpty() ? "归还未完成，请重新核对" : result.message;
            clearCounterPreview();
            setFeedback(message, true);
            QMessageBox::warning(this, "归还未完成", message);
            return;
        }
        message = QString("归还成功：借阅 #%1 · 条码 %2 · %3")
            .arg(result.data->loanId).arg(barcode, result.data->copyStatus);
    }
    counterAccount_->clear();
    counterBarcode_->clear();
    clearCounterPreview();
    counterPreview_->setPlainText(message);
    loansAccount_->clear();
    loansTitle_->clear();
    loansBarcode_->setText(barcode);
    loansScope_->setCurrentIndex(0);
    refreshCurrentBook();
    refreshPendingShelving();
    refreshAdminLoans();
    setFeedback(message);
    QMessageBox::information(this, borrowing ? "借出完成" : "归还完成", message);
}

void MainWindow::refreshAdminLoans()
{
    if (!service_ || !service_->session()
        || service_->session()->role != library::Role::Admin) return;
    library::LoanFilter filter;
    filter.accountNo = loansAccount_->text().trimmed();
    filter.title = loansTitle_->text().trimmed();
    filter.barcode = loansBarcode_->text().trimmed();
    const library::LoanScope scopes[] = {library::LoanScope::All, library::LoanScope::Open,
        library::LoanScope::Overdue, library::LoanScope::Returned};
    filter.scope = scopes[qBound(0, loansScope_->currentIndex(), 3)];
    auto result = service_->searchLoans(filter);
    adminLoanRows_->clear();
    adminLoanDetail_->clear();
    adminLoanData_.clear();
    if (!result.data) {
        const QString message = result.message.isEmpty() ? "借阅记录查询失败" : result.message;
        adminLoanDetail_->setPlainText(message);
        setFeedback(message, true);
        return;
    }
    const int total = result.data->size();
    adminLoanData_ = result.data->mid(0, 200);
    for (int i = 0; i < adminLoanData_.size(); ++i) {
        const auto &loan = adminLoanData_.at(i);
        const QString status = loan.returnedAt.isValid() ? "已归还" : loan.overdue ? "已逾期" : "未归还";
        auto *row = new QListWidgetItem(QString("#%1 · %2 · %3 · %4")
            .arg(loan.loanId).arg(loan.title, loan.accountNo, status), adminLoanRows_);
        row->setData(Qt::UserRole, i);
    }
    if (total == 0) adminLoanDetail_->setPlainText("当前筛选下没有借阅记录。");
    else if (total > adminLoanData_.size())
        adminLoanDetail_->setPlainText(QString("共 %1 条，显示最新 %2 条。请缩小筛选范围查看更多。")
            .arg(total).arg(adminLoanData_.size()));
    setFeedback(QString("找到 %1 条借阅记录。 ").arg(total));
}

void MainWindow::showAdminLoan(QListWidgetItem *item)
{
    if (!item) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= adminLoanData_.size()) return;
    const auto &loan = adminLoanData_.at(index);
    const QString borrowChannel = loan.borrowChannel == library::BorrowChannel::Kiosk ? "自助机"
        : loan.borrowChannel == library::BorrowChannel::Pickup ? "预约核销" : "柜台现场";
    const QString returnChannel = !loan.returnChannel ? "未归还"
        : *loan.returnChannel == library::ReturnChannel::Kiosk ? "自助机" : "柜台";
    adminLoanDetail_->setPlainText(QString(
        "借阅编号：%1\n状态：%2\n读者：%3（%4）\n图书：《%5》 · 书目编号 %6\n"
        "实体条码：%7\n借出时间：%8\n应还时间：%9\n实际归还：%10\n"
        "借出渠道：%11\n归还渠道：%12\n续借次数：%13%14")
        .arg(loan.loanId)
        .arg(loan.returnedAt.isValid() ? "已归还" : loan.overdue ? "已逾期" : "未归还")
        .arg(loan.readerName, loan.accountNo, loan.title)
        .arg(loan.bookId).arg(loan.barcode, displayTime(loan.borrowedAt),
            displayTime(loan.dueAt), displayTime(loan.returnedAt), borrowChannel, returnChannel)
        .arg(loan.renewalCount)
        .arg(loan.reservationId ? QString("\n关联预约：#%1").arg(*loan.reservationId) : QString()));
}

void MainWindow::setFeedback(const QString &message, bool error)
{
    feedback_->setText(message.trimmed());
    feedback_->setStyleSheet(error ? "color: #df544d;" : "");

}

void MainWindow::updateControls()
{
    const bool connected = static_cast<bool>(service_);
    const bool loggedIn = connected && service_->session().has_value();
    for (auto *field : {host_, databaseName_, databaseUser_, databasePassword_})
        field->setEnabled(!connected);
    port_->setEnabled(!connected);
    connectButton_->setEnabled(!connected);
    disconnectButton_->setEnabled(connected);
    loginGroup_->setEnabled(connected);
    role_->setEnabled(connected && !loggedIn);
    account_->setEnabled(connected && !loggedIn);
    password_->setEnabled(connected && !loggedIn);
    loginButton_->setEnabled(connected && !loggedIn);
    logoutButton_->setEnabled(loggedIn);
    catalogGroup_->setEnabled(loggedIn);
    const bool reader = loggedIn && service_->session()->role == library::Role::Reader;
    const bool admin = loggedIn && service_->session()->role == library::Role::Admin;
    readersButton_->setVisible(admin);
    syncShell();
    requestsGroup_->setEnabled(reader);
    readerLoansGroup_->setEnabled(reader);
    adminShelfGroup_->setEnabled(admin);
    counterGroup_->setEnabled(admin);
    adminLoansGroup_->setEnabled(admin);
    updateBookAction();
    cancelRequestButton_->setEnabled(reader && selectedRequestId_ != 0
        && (selectedRequestKind_ == 0 ? selectedRequestStatus_ == "待取书"
                                      : selectedRequestStatus_ == "排队中"));
    shelveButton_->setEnabled(admin && !selectedBarcode_.isEmpty());
    confirmCounterButton_->setEnabled(admin && counterMode_ != CounterMode::None);
    previousActivityButton_->setEnabled(reader && activityPage_ > 1);
    nextActivityButton_->setEnabled(reader && static_cast<quint64>(activityPage_) * 10 < activityTotal_);
}
