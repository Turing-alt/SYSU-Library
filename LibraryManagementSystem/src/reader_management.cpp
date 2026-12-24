#include "main_window.h"
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
using namespace library;

bool confirm(QWidget *parent, const QString &action, const QString &body)
{
    QMessageBox box(QMessageBox::Question, action, body, QMessageBox::NoButton, parent);
    box.setTextFormat(Qt::PlainText);
    auto *back = box.addButton("返回", QMessageBox::RejectRole);
    auto *ok = box.addButton(action, QMessageBox::AcceptRole);
    box.setDefaultButton(back);
    box.exec();
    return box.clickedButton() == ok;
}

class ReadersDialog final : public QDialog {
    LibraryService &service;
    QLineEdit *term = new QLineEdit;
    QListWidget *list = new QListWidget;
    QLabel *profile = new QLabel;
    QLabel *feedback = new QLabel;
    QPushButton *edit = new QPushButton("编辑资料");
    QPushButton *toggle = new QPushButton("停用账号");
    QPushButton *lift = new QPushButton("解除逾期禁借");
    QTableWidget *history = new QTableWidget(0, 6);
    std::optional<ReaderIdentity> reader;

    void loadReader()
    {
        reader.reset();
        history->setRowCount(0);
        for (auto *button : {edit, toggle, lift}) button->setEnabled(false);
        profile->setText("请选择读者查看资料与借阅情况。");
        auto *row = list->currentItem();
        if (!row) return;
        auto result = service.findCounterReader(row->data(Qt::UserRole).toString());
        if (!result.data) {
            profile->setText(result.message);
            return;
        }
        const auto &r = *result.data;
        reader = ReaderIdentity{r.readerId, r.accountNo, r.readerName, r.accountStatus, r.readerType};
        profile->setText(QString("%1  ·  %2  ·  %3  ·  %4\n在借 %5 / %6 册    借期 %7 天\n%8")
            .arg(r.readerName, r.accountNo, r.readerType, r.accountStatus)
            .arg(r.borrowed).arg(r.limit).arg(r.days)
            .arg(r.reason.isEmpty() ? QString("借阅资格正常") : r.reason));
        edit->setEnabled(true);
        toggle->setText(r.accountStatus == "正常" ? "停用账号" : "启用账号");
        toggle->setEnabled(true);
        // 停用状态会优先显示，可能同时存在尚未解除的逾期限制。
        lift->setEnabled(r.unresolvedOverdue > 0);
        LoanFilter filter;
        filter.accountNo = r.accountNo;
        auto loans = service.searchLoans(filter);
        if (!loans.data) {
            profile->setText(profile->text() + "\n" + loans.message);
            return;
        }
        if (loans.data->isEmpty()) profile->setText(profile->text() + "\n暂无借阅记录。");
        for (const auto &loan : *loans.data) {
            const QString format = "yyyy-MM-dd HH:mm";
            const QString status = loan.returnedAt.isValid() ? "已归还" : loan.overdue ? "已逾期" : "在借";
            const QStringList cells{loan.title, loan.barcode, status, loan.borrowedAt.toString(format),
                                    loan.dueAt.toString(format), loan.returnedAt.toString(format)};
            int i = history->rowCount();
            history->insertRow(i);
            history->setVerticalHeaderItem(i, new QTableWidgetItem(QString::number(loan.loanId)));
            for (int j = 0; j < cells.size(); ++j) {
                auto *cell = new QTableWidgetItem(cells[j]);
                cell->setToolTip(cells[j]);
                history->setItem(i, j, cell);
            }
        }
    }

    void reload(const QString &account = {}, QString message = {})
    {
        list->clear();
        loadReader();
        auto result = service.searchReaders(term->text());
        if (!result.data) {
            feedback->setText(message + " " + result.message);
            return;
        }
        QListWidgetItem *match = nullptr;
        for (const auto &r : *result.data) {
            auto *item = new QListWidgetItem(QString("%1  ·  %2\n%3  ·  %4")
                 .arg(r.name, r.accountStatus, r.accountNo, r.readerType), list);
            item->setData(Qt::UserRole, r.accountNo);
            if (r.accountNo == account) match = item;
        }
        if (match) list->setCurrentItem(match);
        else if (list->count() == 1) list->setCurrentRow(0);
        feedback->setText(message + QString("  共 %1 位读者").arg(list->count()));
    }

    void editor(bool create)
    {
        if (!create && !reader) return;
        const ReaderIdentity original = create ? ReaderIdentity{} : *reader;
        QDialog form(this);
        form.setWindowTitle(create ? "登记读者" : "编辑读者资料");
        form.setMinimumWidth(410);
        auto *fields = new QFormLayout(&form);
        auto *account = new QLineEdit(original.accountNo);
        account->setReadOnly(!create);
        auto *name = new QLineEdit(original.name);
        auto *type = new QComboBox;
        type->addItems({"学生", "教职工"});
        if (!create) type->setCurrentText(original.readerType);
        fields->addRow("学号或工号", account);
        fields->addRow("姓名", name);
        fields->addRow("读者类型", type);
        QLineEdit *password = nullptr, *repeat = nullptr;
        if (create) {
            password = new QLineEdit;
            repeat = new QLineEdit;
            for (auto *line : {password, repeat}) line->setEchoMode(QLineEdit::Password);
            fields->addRow("初始密码", password);
            fields->addRow("再次输入", repeat);
        }
        auto *cancel = new QPushButton("取消");
        auto *save = new QPushButton(create ? "确认登记" : "保存修改");
        fields->addRow(cancel, save);
        cancel->setAutoDefault(false);
        save->setAutoDefault(false);
        connect(cancel, &QPushButton::clicked, &form, &QDialog::reject);
        connect(save, &QPushButton::clicked, &form, [&] {
            if (create && password->text() != repeat->text()) {
                QMessageBox::warning(&form, "未登记", "两次输入的密码不一致。");
                return;
            }
            if (!create && original.name == name->text().trimmed() && original.readerType == type->currentText()) {
                form.reject();
                return;
            }
            if (!create && original.readerType != type->currentText()
                && !confirm(&form, "修改读者类型", "修改后将按新类型计算借阅额度和新借图书的借期。已有借阅的应还时间保持不变。")) return;
            save->setEnabled(false);
            auto result = create
                ? service.registerReader(account->text(), name->text(), type->currentText(), password->text())
                : service.updateReader(original, name->text(), type->currentText(), original.accountStatus);
            if (!result.data) {
                QMessageBox::warning(&form, "保存失败", result.message);
                save->setEnabled(true);
                return;
            }
            form.accept();
        });
        if (form.exec() == Accepted) {
            term->setText(account->text().trimmed());
            reload(term->text(), create ? "已登记读者。" : "已更新资料。");
        }
    }

public:
    ReadersDialog(QWidget *parent, LibraryService &backend) : QDialog(parent), service(backend)
    {
        setWindowTitle("馆员 · 读者管理");
        resize(1040, 600);
        auto *layout = new QVBoxLayout(this);
        auto *bar = new QHBoxLayout;
        term->setPlaceholderText("输入姓名、学号或工号，留空查看全部");
        auto *search = new QPushButton("查询 / 刷新");
        auto *add = new QPushButton("登记读者");
        bar->addWidget(term, 1);
        bar->addWidget(search);
        bar->addWidget(add);
        layout->addLayout(bar);
        auto *split = new QSplitter(Qt::Horizontal);
        split->addWidget(list);
        list->setMinimumWidth(210);
        list->setSpacing(3);
        auto *right = new QWidget;
        split->addWidget(right);
        split->setStretchFactor(1, 1);
        auto *details = new QVBoxLayout(right);
        for (auto *label : {profile, feedback}) {
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
        }
        details->addWidget(profile);
        auto *actions = new QHBoxLayout;
        for (auto *button : {edit, toggle, lift}) actions->addWidget(button);
        actions->addStretch();
        details->addLayout(actions);
        details->addWidget(new QLabel("借阅记录"));
        history->setHorizontalHeaderLabels({"书名", "条码", "状态", "借出时间", "应还时间", "归还时间"});
        history->setEditTriggers(QAbstractItemView::NoEditTriggers);
        history->setSelectionBehavior(QAbstractItemView::SelectRows);
        history->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        details->addWidget(history, 1);
        layout->addWidget(split, 1);
        auto *footer = new QHBoxLayout;
        auto *back = new QPushButton("返回");
        footer->addWidget(feedback, 1);
        footer->addWidget(back);
        layout->addLayout(footer);
        for (auto *button : {search, add, edit, toggle, lift, back}) button->setAutoDefault(false);
        connect(back, &QPushButton::clicked, this, &QDialog::accept);
        connect(list, &QListWidget::currentRowChanged, this, [this] { loadReader(); });
        connect(search, &QPushButton::clicked, this, [this] {
            const auto account = reader ? reader->accountNo : QString();
            reload(account);
        });
        connect(term, &QLineEdit::returnPressed, search, &QPushButton::click);
        connect(term, &QLineEdit::textEdited, this, [this] {
            list->clear();
            loadReader();
            feedback->setText("按回车查询读者。");
        });
        connect(add, &QPushButton::clicked, this, [this] { editor(true); });
        connect(edit, &QPushButton::clicked, this, [this] { editor(false); });
        connect(toggle, &QPushButton::clicked, this, [this] {
            if (!reader) return;
            const auto r = *reader;
            const bool stop = r.accountStatus == "正常";
            if (!confirm(this, toggle->text(), QString("%1（%2）\n%3").arg(r.name, r.accountNo,
                stop ? "停用后无法登录和借书，仍可归还图书。" : "启用后仍需遵守借阅额度和逾期限制。"))) return;
            toggle->setEnabled(false);
            auto result = service.updateReader(r, r.name, r.readerType, stop ? "停用" : "正常");
            reload(r.accountNo, result.data ? (stop ? QString("账号已停用。") : QString("账号已启用。")) : result.message);
        });
        connect(lift, &QPushButton::clicked, this, [this] {
            if (!reader) return;
            const auto r = *reader;
            if (!confirm(this, "解除逾期禁借", QString("解除 %1（%2）目前所有逾期借阅的禁借限制？\n未还图书仍需归还，停用账号不会自动启用。")
                .arg(r.name, r.accountNo))) return;
            lift->setEnabled(false);
            auto result = service.liftBorrowRestriction(r.readerId);
            reload(r.accountNo, !result.data ? result.message : *result.data == 0
                ? QString("没有待解除的限制。") : QString("已解除 %1 条逾期限制。").arg(*result.data));
        });
        reload();
    }
};
}

void MainWindow::manageReaders()
{
    if (!service_ || !service_->session() || service_->session()->role != library::Role::Admin) return;
    ReadersDialog dialog(this, *service_);
    dialog.exec();
    clearCounterPreview();
    if (!adminLoanData_.isEmpty()) refreshAdminLoans();
}
