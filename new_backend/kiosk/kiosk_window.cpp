#include "kiosk_window.h"
#include "artwork.h"
#include <QApplication>
#include <QLabel>
#include <QBoxLayout>
#include <QPainter>
#include <QVariantAnimation>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QKeyEvent>
#include <QTimeZone>

using namespace library;
namespace {
const QTimeZone china = QTimeZone::fromSecondsAheadOfUtc(8*3600);
QString localTime(const QDateTime &t)
{
    return t.toTimeZone(china).toString("yyyy-MM-dd  HH:mm:ss");
}

QLabel *label(const QString &text, const QString &name = {})
{
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setObjectName(name);
    return l;
}


QFont face(QString family,int px,bool bold=false,double spacing=0)
{
    QFont f(family);
    f.setPixelSize(px);
    f.setBold(bold);
    f.setLetterSpacing(QFont::AbsoluteSpacing,spacing);
    return f;
}
const QString serif="STZhongsong", mono="Consolas";

class ModeButton final : public QPushButton {
    QVariantAnimation sweep;
    bool loan;
public:
    explicit ModeButton(bool borrow):loan(borrow) {
        setObjectName(loan?"borrowTab":"returnTab");
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setText(loan?"借书 BORROW":"还书 RETURN");
        setCursor(Qt::PointingHandCursor);
        sweep.setDuration(260);
        sweep.setStartValue(0.);
        sweep.setEndValue(1.);
        sweep.setEasingCurve(QEasingCurve::OutCubic);
        connect(&sweep,&QVariantAnimation::valueChanged,this,[this]{update();});
    }
    void enterEvent(QEnterEvent *e) override {
        QPushButton::enterEvent(e);
        sweep.setDirection(QAbstractAnimation::Forward);
        sweep.start();
    }
    void leaveEvent(QEvent *e) override {
        QPushButton::leaveEvent(e);
        sweep.setDirection(QAbstractAnimation::Backward);
        sweep.start();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const auto ink=window()->palette().windowText().color(),paper=window()->palette().button().color();
        const int pad=width()*.065;
        auto draw=[&](QColor color){
            p.setPen(color);
            p.setFont(face(mono,qMax(12,int(height()*.085))));
            p.drawText(pad,height()*.32,loan?"01 / PROCESS":"02 / PROCESS");
            p.setFont(face(serif,qMin(int(width()*.085),int(height()*.25))));
            p.drawText(pad,height()*.70,text());
        };
        draw(ink);
        p.save();
        QRect lit(0,0,isDown()?width():int(width()*sweep.currentValue().toDouble()),height());
        p.setClipRect(lit);
        p.fillRect(lit,ink);
        draw(paper);
        p.restore();
        p.setPen(hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)?ink:palette().mid().color());
        p.drawRect(rect().adjusted(0,0,-1,-1));
    }
};

class Seal final : public QLabel {
public:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width()/2.,height()/2.);
        const double unit=qMin(width()/400.,height()/420.);
        p.scale(unit,unit);
        p.rotate(-8);
        const QColor ink=palette().windowText().color();
        p.setPen(QPen(ink,2.6));
        p.drawRect(-163,-176,326,352);
        p.drawRect(-158,-171,316,342);
        p.setFont(face(serif,86,true,4));
        p.drawText(QRect(-155,-144,310,110),Qt::AlignCenter,text().left(2));
        p.drawText(QRect(-155,-34,310,110),Qt::AlignCenter,"成功");
        p.setPen(QPen(ink,1));
        p.drawLine(-103,94,103,94);
        p.setFont(face(mono,15,true,5));
        p.drawText(QRect(-150,98,300,46),Qt::AlignCenter,"COMPLETED");
    }
};

QPushButton *button(QString text,QString name,bool primary=false)
{
    auto *b=new QPushButton(text);
    b->setObjectName(name);
    b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
    b->setProperty("primary",primary);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QVBoxLayout *stack(QWidget *page)
{
    auto *layout=new QVBoxLayout(page);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    return layout;
}
void clearRows(QWidget *w)
{
    while(auto *item=w->layout()->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}
void row(QWidget *w,const QString &caption,const QString &value)
{
    auto *item=new QWidget;
    auto *line=new QHBoxLayout(item);
    line->setContentsMargins(0,0,0,0);
    auto *key=label(caption,"muted");
    auto *data=label(value);
    data->setWordWrap(true);
    data->setToolTip(value);
    data->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    line->addWidget(key,3);
    line->addWidget(data,7);
    w->layout()->addWidget(item);
}
}

KioskWindow::KioskWindow(const QSqlDatabase &db)
    : service(db)
{
    setWindowTitle("中山大学图书馆  ·  自助借还书");
    setWindowIcon(lineIcon(Mark::Book));
    setMinimumSize(940,660);
    resize(1240,800);
    pages=new QStackedWidget(this);
    pages->setObjectName("panel");
    pages->addWidget(makeForm());
    pages->addWidget(makeReview(false));
    pages->addWidget(makeReview(true));
    pages->addWidget(makeHelp());
    pages->addWidget(makeHome());

    privacy=label("","muted");
    help=button("使用帮助","help");
    reset=button("← 返回首页","reset");
    theme=button("☼","theme");
    for(QWidget *w:QList<QWidget*>{privacy,help,reset,theme}) w->setParent(this);
    connect(theme,&QPushButton::clicked,this,[this]{ light=!light; restyle(); });
    connect(reset,&QPushButton::clicked,this,&KioskWindow::resetKioskForm);
    connect(help,&QPushButton::clicked,this,[this]{
        helpFromEntry=pages->currentIndex()==Entry;
        pages->setCurrentIndex(Help);
    });
    connect(pages,&QStackedWidget::currentChanged,this,[this](int page){
        help->setVisible(page==Home||page==Entry);
        reset->setVisible(page==Review||page==Entry);
        privacy->setVisible(page!=Home);
        update();
    });
    connect(&ticker,&QTimer::timeout,this,&KioskWindow::updateClock);
    confirmDelay.setSingleShot(true);
    connect(&confirmDelay,&QTimer::timeout,this,[this]{
        if(pages->currentIndex()==Review){
            confirm->setEnabled(true);
            confirm->setFocus();
        }
    });
    ticker.start(1000);
    qApp->installEventFilter(this);
    resetKioskForm();
}
KioskWindow::~KioskWindow() { qApp->removeEventFilter(this); }

QRect KioskWindow::frame() const
{
    const int split=qBound(int(width()*.34),int(height()*.57),int(width()*.39));
    const int gap=qMin(int(height()*.115),int(width()*.069));
    return {split+gap,int(height()*.1),width()-split-gap*2,int(height()*.80)};
}
void KioskWindow::resizeEvent(QResizeEvent *)
{
    const auto box=frame();
    const int x=box.width()*.085;
    pages->setGeometry(box.adjusted(x,box.height()*.16,-x,-box.height()*.09));
    privacy->setGeometry(box.left(),box.bottom()+4,box.width(),height()*.065);
    const int left=width()*.043, y=height()*.154;
    reset->setGeometry(left,y,116,40);
    help->setGeometry(left,y+44,116,40);
    theme->setGeometry(width()-58,height()-56,42,42);
    restyle();
}
void KioskWindow::restyle()
{
    const int px=qBound(13,height()/60,23);
    const QString ink=light?"#202021":"#e2e1df",panel=light?"#fafafa":"#0b0b0b";
    const QString muted=light?"#555556":"#a3a3a5",line=light?"#c9c9ca":"#373738";
    auto pal=palette();
    pal.setColor(QPalette::ButtonText,QColor(ink));
    pal.setColor(QPalette::WindowText,QColor(ink));
    pal.setColor(QPalette::Button,QColor(panel));
    pal.setColor(QPalette::Mid,QColor(line));
    setPalette(pal);
    theme->setText(light?"☾":"☼");
    theme->setAccessibleName(light?"切换暗色模式":"切换亮色模式");
    setStyleSheet(QString(R"(
        QLabel,QPushButton,QLineEdit { color:%1; font:%5px 'Microsoft YaHei'; background:transparent; }
        QLabel#muted,QLabel#identity {color:%3;}
        QLabel#section {font:bold %5px 'Microsoft YaHei';}
        QLabel#bookTitle {font:bold %6px 'STZhongsong';}
        QLineEdit {font:%7px 'Georgia';border:0;border-bottom:1px solid %4;
                   placeholder-text-color:%3;selection-color:%2;selection-background-color:%1;}
        QLineEdit:focus {border-bottom:1px solid %1;}
        QPushButton {border:1px solid transparent;}
        QPushButton:hover,QPushButton:focus {border-color:%3;}
        QPushButton[primary="true"] {background:%1;color:%2;font:bold %5px 'Microsoft YaHei';letter-spacing:2px;}
        QPushButton[primary="true"]:hover,QPushButton[primary="true"]:focus {background:%2;color:%1;border-color:%1;}
        QPushButton:disabled {color:%3;background:%4;}
        QPushButton#preview, QPushButton#confirm {
            background:#e2e1df;color:#0b0b0b;border:2px solid #e2e1df;
        }
        QPushButton#preview:hover, QPushButton#confirm:hover,
        QPushButton#preview:focus, QPushButton#confirm:focus {border-color:#777777;}
        QPushButton#preview:pressed, QPushButton#confirm:pressed {border-color:#333333;}
        QPushButton#preview:disabled, QPushButton#confirm:disabled {color:#737373;border-color:#e2e1df;}
        QPushButton#theme {border:1px solid %3;border-radius:21px;font:22px 'Segoe UI Symbol';}
        QWidget#details {border-left:2px solid %1;padding-left:0;}
    )").arg(ink,panel,muted,line).arg(px).arg(qMin(height()/24,pages->width()/13)).arg(qMin(height()/18,pages->width()/11)));
    update();
}

void KioskWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto box=frame();
    const int w=width(),h=height(), split=box.left()-(w-box.right()-1);
    const QColor paper=light?"#ffffff":"#040404",ink=palette().windowText().color();
    const QColor muted=light?"#565657":"#949496",line=palette().mid().color();
    const int page=pages->currentIndex();
    const int stage=page==Home||page==Help?0:page+1;
    const QStringList titles={"模式选择","信息录入","信息核对","办理完成"};
    const QStringList states={"SYSTEM_READY","DATA_INPUT_REQUIRED","VERIFICATION_STAGE","TRANSACTION_COMPLETE"};
    p.fillRect(rect(),paper);
    p.fillRect(box,palette().button());
    p.setPen(line);
    p.drawLine(split,0,split,h);
    p.drawRect(box);
    const int small=qMax(12,h/78),left=w*.043,axis=split-h*.047;
    p.setPen(muted);
    p.setFont(face(mono,small));
    p.drawText(left,h*.07,"ARCHIVE_ACCESS_POINT");
    p.drawText(left,h*.92,"SYSU  /  SELF-SERVICE");
    p.drawText(left,h*.92+small*1.5,stage?(borrowing?"MODE: BORROW":"MODE: RETURN"):"LIBRARY TERMINAL");
    p.setFont(face(serif,qMin(h/47,split/14),true));
    p.setPen(ink);
    p.drawText(left,h*.105,"中山大学图书馆 · 典藏处");

    const int size=qMin(int(h*.119),int(split*.245));
    p.setFont(face(serif,size,true));
    p.setPen(light?QColor("#383838"):QColor("#bebebe"));
    const QString title=page==Help?"使用帮助":titles[stage];
    for(int i=0;i<4;i++)
        p.drawText(QRect(axis-size-h*.019,h*.51+(i-2)*size,size,size),Qt::AlignCenter|Qt::TextDontClip,title.mid(i,1));
    p.setPen(line);
    p.drawLine(axis,h*.14,axis,h*.86);
    const int r=qMax(4,h/190);
    for(int i=0;i<4;i++){
        QPoint center(axis,h*(.14+.24*i));
        if(i<=stage){
            QRadialGradient glow(center,3.8*r);
            QColor halo=ink;halo.setAlpha(95);glow.setColorAt(0,halo);
            halo.setAlpha(0);glow.setColorAt(1,halo);
            p.setBrush(glow);p.setPen(Qt::NoPen);p.drawEllipse(center,4*r,4*r);
        }
        p.setBrush(i<=stage?ink:paper);p.setPen(i<=stage?ink:muted);
        p.drawEllipse(center,r,r);
    }
    p.setPen(muted);
    p.setFont(face(mono,qMax(11,h/85),false,qMin(3.,box.width()/400.)));
    const auto now=QDateTime::currentDateTimeUtc().toTimeZone(china);
    const QRect bar(pages->x(),box.y()+box.height()*.07,pages->width(),box.height()*.05);
    p.drawText(bar,Qt::AlignLeft|Qt::AlignVCenter,"STATUS: "+(page==Help?QString("HELP"):states[stage]));
    p.drawText(bar,Qt::AlignRight|Qt::AlignVCenter,now.toString("HH:mm:ss"));
    if(page!=Receipt){
        p.setPen(line);
        for(int n=0;n<30;n++){
            int x=box.right()-box.width()*.036-n*qMax(3,box.width()/165);
            p.drawLine(x,box.bottom()-box.height()*.079,x,box.bottom()-box.height()*.027);
        }
    }
}

QWidget *KioskWindow::makeHome()
{
    auto *page=new QWidget;
    auto *layout=stack(page);
    borrowTab=new ModeButton(true);
    returnTab=new ModeButton(false);
    layout->addWidget(borrowTab,32);
    layout->addStretch(8);
    layout->addWidget(returnTab,32);
    layout->addStretch(28);
    connect(borrowTab,&QPushButton::clicked,this,[this]{chooseMode(true);});
    connect(returnTab,&QPushButton::clicked,this,[this]{chooseMode(false);});
    return page;
}

QWidget *KioskWindow::makeForm()
{
    auto *form=new QWidget;
    auto *layout=stack(form);
    auto field=[&](QString id,QString placeholder,QString caption){
        layout->addWidget(label(caption,"muted"),5);
        auto *edit=new QLineEdit;
        edit->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
        edit->setObjectName(id);
        edit->setAccessibleName(caption);
        edit->setPlaceholderText(placeholder);
        edit->setClearButtonEnabled(true);
        layout->addWidget(edit,17);
        return edit;
    };
    layout->addStretch(10);
    account=field("account","2024XXXX","READER ID   /   学号或工号");
    identity=label("","identity");
    layout->addWidget(identity,8);
    layout->addStretch(4);
    barcode=field("barcode","ARCH-0000","ACCESSION NO.   /   馆藏条码");
    hint=label("","hint");
    hint->setWordWrap(true);
    layout->addWidget(hint,15);
    preview=button("核对图书信息  /  VERIFY BOOK INFO","preview",true);
    layout->addWidget(preview,13);
    layout->addStretch(4);
    connect(account,&QLineEdit::textChanged,this,[this] {
        service.clearKioskPreview();
        identity->clear();
        showHint();
    });
    connect(barcode,&QLineEdit::textChanged,this,[this] {
        service.clearKioskPreview();
        showHint();
    });
    connect(account,&QLineEdit::returnPressed,this,[this] {
        if (identify()) barcode->setFocus();
    });
    connect(barcode,&QLineEdit::returnPressed,this,&KioskWindow::previewBook);
    connect(preview,&QPushButton::clicked,this,&KioskWindow::previewBook);
    return form;
}


QWidget *KioskWindow::makeReview(bool receipt)
{
    auto *page=new QWidget;
    auto *layout=stack(page);
    if(receipt){
        receiptTitle=new Seal;
        layout->addWidget(receiptTitle,56);
        receiptRows=new QWidget;
        stack(receiptRows);
        layout->addWidget(receiptRows,21);
        receiptNote=label("","muted");
        receiptNote->setWordWrap(true);
        layout->addWidget(receiptNote,10);
        done=button("返回  /  RETURN","done",true);
        layout->addWidget(done,13);
        connect(done,&QPushButton::clicked,this,&KioskWindow::resetKioskForm);
    }else{
        auto *details=new QWidget;
        details->setObjectName("details");
        auto *body=stack(details);
        body->setContentsMargins(22,0,0,0);
        reviewTitle=label("","section");
        body->addWidget(reviewTitle,1);
        bookTitle=label("","bookTitle");
        bookTitle->setWordWrap(true);
        body->addWidget(bookTitle,4);
        reviewRows=new QWidget;
        stack(reviewRows);
        body->addWidget(reviewRows,6);
        reviewNote=label("","muted");
        reviewNote->setWordWrap(true);
        body->addWidget(reviewNote,2);
        layout->addStretch(2);
        layout->addWidget(details,74);
        auto *back=button("← 返回修改","back");
        back->setMinimumWidth(126);
        layout->addWidget(back,11,Qt::AlignLeft);
        confirm=button("","confirm",true);
        layout->addWidget(confirm,13);
        connect(back,&QPushButton::clicked,this,&KioskWindow::showEntry);
        connect(confirm,&QPushButton::clicked,this,&KioskWindow::submit);
    }
    return page;
}
QWidget *KioskWindow::makeHelp()
{
    auto *page = new QWidget;
    auto *box = new QVBoxLayout(page);
    box->setContentsMargins(4,0,4,0);
    box->addWidget(label("使用帮助","section"));
    box->addSpacing(12);
    
    const QStringList instructions = {
        "选择借书或还书，输入学号或工号。按回车可核对身份，学生和教职工均可使用。",
        "扫描书上的馆藏条形码，或手动输入。每次办理一册，请勿输入 ISBN。",
        "核对书名和读者信息后再确认。借书时自动匹配本人预约。还书时请将图书放入还书区。",
        "如遇禁借，请联系管理员解封。禁借期间仍可还书。"
    };
    for (const auto &text : instructions) {
        auto *l = label(text,text==instructions.last() ? "note":"");
        l->setWordWrap(true);
        box->addWidget(l,1);
    }
    auto *back = button("返回办理   /   BACK","closeHelp",true);
    box->addWidget(back,1);
    connect(back,&QPushButton::clicked,this,[this]{
        pages->setCurrentIndex(helpFromEntry?Entry:Home);
        if(helpFromEntry) account->setFocus();
    });
    return page;
}

// 仅记录按键和点击。屏幕时钟刷新、鼠标漂移不会让旧读者的信息一直留在屏幕上。
bool KioskWindow::eventFilter(QObject *target,QEvent *event)
{
    if (event->type()==QEvent::KeyPress || event->type()==QEvent::MouseButtonPress
        || event->type()==QEvent::TouchBegin) {
        auto *w = qobject_cast<QWidget *>(target);
        if (w && (w==this || isAncestorOf(w))) {
            if (event->type()==QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape) {
                resetKioskForm();
                return true;
            }
            if (pages->currentIndex()!=Receipt) idle.restart();
        }
    }
    return QWidget::eventFilter(target,event);
}

void KioskWindow::updateClock()
{
    update();
    const bool receipt = pages->currentIndex()==Receipt;
    const bool active = pages->currentIndex()!=Home;
    int seconds = (receipt ? 15:90) - int(idle.elapsed()/1000);
    if (active && seconds<=0 && !submitting) {
        resetKioskForm();
        return;
    }
    if (active && (receipt || seconds<=30))
        privacy->setText(QString("%1 秒后自动清屏，返回首页").arg(seconds));
    else
        privacy->setText("为保护个人信息，90 秒无操作将自动清屏");
}

void KioskWindow::chooseMode(bool borrow)
{
    borrowing=borrow;
    resetKioskForm();
    showEntry();
    account->setFocus();
}

void KioskWindow::resetKioskForm()
{
    // setText 同时清空撤销历史，下一位读者按 Ctrl+Z 也无法恢复旧输入。
    account->setText({});
    barcode->setText({});
    identity->clear();
    clearRows(receiptRows);
    receiptNote->clear();
    receiptTitle->clear();
    idle.restart();
    showEntry();
    pages->setCurrentIndex(Home);
    borrowTab->setFocus(Qt::OtherFocusReason);
    updateClock();
}

// 返回修改时保留输入，但销毁原预览，必须重新核对。
void KioskWindow::showEntry()
{
    confirmDelay.stop();
    service.clearKioskPreview();
    clearRows(reviewRows);
    reviewNote->clear();
    reviewTitle->clear();
    bookTitle->clear();
    returnTitle.clear();
    late=false;
    pages->setCurrentIndex(Entry);
    showHint();
    barcode->setFocus();
}

void KioskWindow::showHint(const QString &error)
{
    hint->setStyleSheet(error.isEmpty()?QString():QString("color:#dc4a42;"));
    hint->setText(error.isEmpty() ? (borrowing ? "每次可借一册，系统将自动匹配您的预约。"
                                              : "每次可还一册，请先核对图书再放入还书区。") : error);
}

bool KioskWindow::identify()
{
    identity->clear();
    auto r = service.findKioskReader(account->text());
    if (!r.data) {
        showHint(r.message);
        account->setFocus();
        account->selectAll();
        return false;
    }
    const auto &reader = *r.data;
    identity->setText(reader.name+"  ·  "+reader.readerType+"  ·  "+reader.accountStatus);
    if (borrowing && reader.accountStatus!="正常") {
        showHint("账号已停用，仍可选择自助还书。");
        return false;
    }
    showHint();
    return true;
}

void KioskWindow::previewBook()
{
    if (pages->currentIndex()!=Entry || !identify()) return;
    const QString number = account->text().trimmed(), code = barcode->text().trimmed();
    if (code.isEmpty()) {
        barcode->setFocus();
        showHint("请扫描或输入图书条形码");
        return;
    }
    clearRows(reviewRows);
    auto addBook = [this](const QString &name,const QString &title, const QString &code) {
        row(reviewRows,"读者",name+"   "+account->text().trimmed());
        bookTitle->setStyleSheet(title.size()>26?"font-size:16px;":title.size()>14?"font-size:21px;":"");
        bookTitle->setText("《"+title+"》");
        row(reviewRows,"图书条码",code);
    };
    if (borrowing) {
        auto result = service.previewKioskLoan(number,code);
        // 无库存时后端也可能附带书目。必须明确校验 code 和 canBorrow。
        if (result.code!=Error::None || !result.data || !result.data->canBorrow) {
            const QString book = result.data ? "《"+result.data->title+"》" : "";
            fail(book + result.message);
            return;
        }
        const auto &p = *result.data;
        reviewTitle->setText(p.reservationId ? "预约取书":"核对借书信息");
        reviewNote->setText(p.reservationId ? "已匹配本人预约，确认借出后将自动核销。" : "请核对本人信息和图书，确认后开始计算借期。");
        addBook(p.reader.name,p.title,p.barcode);
        row(reviewRows,"图书状态",p.copyStatus);
        row(reviewRows,"当前在借",QString("%1 / %2 册").arg(p.borrowed).arg(p.limit));
        row(reviewRows,"借期",QString::number(p.days)+" 天");
    } else {
        auto result = service.previewKioskReturn(number,code);
        if (!result.data) { fail(result.message); return; }
        const auto &p = *result.data;
        late = p.overdue;
        returnTitle=p.title;
        reviewTitle->setText("核对还书信息");
        reviewNote->setText(late ? "本书已逾期，仍可归还。请将图书放入还书区后确认。":"请将图书放入还书区，核对无误后确认归还。");
        addBook(p.readerName,p.title,p.barcode);
        row(reviewRows,"借出时间",localTime(p.borrowedAt));
        row(reviewRows,"应还时间",localTime(p.dueAt));
    }
    confirm->setText(borrowing ? "确认借书  /  CONFIRM BORROW":"确认还书  /  CONFIRM RETURN");
    pages->setCurrentIndex(Review);
    // 防止在原按钮位置连点两次，跳过核对直接办理。
    confirm->setEnabled(false);
    confirmDelay.start(450);
}

void KioskWindow::fail(const QString &reason)
{
    showEntry();
    barcode->selectAll();
    showHint(reason.isEmpty() ? "办理未完成，请重新核对。" : reason);
}

void KioskWindow::submit()
{
    if (submitting || confirmDelay.isActive() || pages->currentIndex()!=Review) return;
    submitting=true;
    confirm->setEnabled(false);
    const QString number=account->text(), code=barcode->text();
    clearRows(receiptRows);
    if (borrowing) {
        auto result = service.borrowAtKiosk(number,code);
        if (!result.data) {
            fail(result.code==Error::ReservationChanged ? "预约已变化，请重新核对并确认。" : result.message);
        } else {
            const auto &loan = *result.data;
            row(receiptRows,"借阅编号",QString::number(loan.loanId));
            row(receiptRows,"书名",loan.title);
            row(receiptRows,"图书条码",loan.barcode);
            row(receiptRows,"借出时间",localTime(loan.borrowedAt));
            row(receiptRows,"应还时间",localTime(loan.dueAt));
            displayReceipt(loan.reservationId ? "预约已核销，请带走图书并按时归还。":"请带走图书，记得按时归还。");
        }
    } else {
        auto result = service.returnAtKiosk(number,code);
        if (!result.data) {
            fail(result.message);
        } else {
            const auto &r = *result.data;
            row(receiptRows,"借阅编号",QString::number(r.loanId));
            row(receiptRows,"书名",returnTitle);
            row(receiptRows,"图书条码",r.barcode);
            row(receiptRows,"归还时间",localTime(r.returnedAt));
            row(receiptRows,"图书状态",r.copyStatus);
            displayReceipt(late ? "图书待上架。如有逾期禁借，仍需联系管理员解封。" : "图书已归还，等待管理员上架。");
        }
    }
    confirm->setEnabled(true);
    submitting=false;
}

void KioskWindow::displayReceipt(const QString &note)
{
    // 办结立即清除输入和预览中的个人信息，只保留这次操作的回执。
    account->setText({});
    barcode->setText({});
    identity->clear();
    clearRows(reviewRows);
    returnTitle.clear();
    service.clearKioskPreview();
    bookTitle->clear();
    reviewTitle->clear();
    reviewNote->clear();
    receiptTitle->setText(borrowing ? "借书成功":"还书成功");
    receiptNote->setText(note);
    pages->setCurrentIndex(Receipt);
    done->setFocus();
    idle.restart();
    updateClock();
}
