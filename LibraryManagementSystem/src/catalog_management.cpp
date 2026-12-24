#include "main_window.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

void MainWindow::editCatalogBook(bool create)
{
    if (!service_ || !service_->session() || service_->session()->role != library::Role::Admin
        || (!create && !currentBook_)) return;
    library::BookDetail book;
    if (!create) {
        auto fresh = service_->getBookDetail(currentBook_->bookId);
        if (!fresh.data) {
            QMessageBox::warning(this, "无法打开书目", fresh.message);
            return;
        }
        book = *fresh.data;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(create ? "新增书目" : QString("编辑书目 #%1").arg(book.bookId));
    dialog.resize(530, 510);
    auto *form = new QFormLayout(&dialog);
    auto field = [&](QString name, QString value) {
        auto *line = new QLineEdit(value, &dialog);
        form->addRow(name, line);
        return line;
    };
    auto *title = field("书名（必填）", book.title);
    auto *author = field("作者（必填）", book.author);
    auto *english = field("英文书名", book.englishTitle);
    auto *isbn = field("ISBN", book.isbn);
    auto *publisher = field("出版社", book.publisher);
    auto *category = field("分类", book.category);
    auto *year = field("出版年份", book.publicationYear ? QString::number(*book.publicationYear) : QString());
    auto *pages = field("页数", book.pageCount ? QString::number(*book.pageCount) : QString());
    auto *cover = field("封面路径", book.coverPath);
    auto *summary = new QPlainTextEdit(book.synopsis, &dialog);
    form->addRow("简介", summary);
    auto *buttons = new QDialogButtonBox(&dialog);
    auto *cancel = buttons->addButton("取消", QDialogButtonBox::RejectRole);
    auto *save = buttons->addButton(create ? "创建书目" : "保存修改", QDialogButtonBox::AcceptRole);
    cancel->setAutoDefault(false);
    save->setAutoDefault(false);
    form->addRow(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(save, &QPushButton::clicked, &dialog, [&] {
        library::BookForm data;
        data.title = title->text().trimmed();
        data.author = author->text().trimmed();
        data.englishTitle = english->text().trimmed();
        data.isbn = isbn->text().trimmed();
        data.publisher = publisher->text().trimmed();
        data.category = category->text().trimmed();
        data.coverPath = cover->text().trimmed();
        data.synopsis = summary->toPlainText();
        if (!year->text().trimmed().isEmpty()) data.publicationYear = year->text().toInt();
        if (!pages->text().trimmed().isEmpty()) data.pageCount = pages->text().toInt();
        if (data.title.toUcs4().size() > 200 || data.author.toUcs4().size() > 150
            || data.publisher.toUcs4().size() > 150 || data.isbn.toUcs4().size() > 20
            || data.category.toUcs4().size() > 50 || data.coverPath.toUcs4().size() > 512) {
            QMessageBox::warning(&dialog, "字段过长",
                "书名最多 200 字，作者和出版社各 150 字，ISBN 20 字，分类 50 字，封面路径 512 字。");
            return;
        }
        save->setEnabled(false);
        auto result = create ? service_->addBook(data) : service_->updateBook(book.bookId, data);
        if (!result.data) {
            QMessageBox::warning(&dialog, "未保存书目", result.message);
            save->setEnabled(true);
            return;
        }
        book = *result.data;
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return;
    catalogPage_ = 1;
    keyword_->setText(QString::number(book.bookId));
    currentBook_ = book;
    refreshCurrentBook();
    refreshPendingShelving();
    clearCounterPreview();
    if (currentBook_)
        setFeedback(QString("已保存书目 #%1《%2》。").arg(book.bookId).arg(book.title));
    if (create && currentBook_) manageCopies();
}

void MainWindow::manageCopies()
{
    if (!service_ || !service_->session() || service_->session()->role != library::Role::Admin
        || !currentBook_) return;
    const auto id = currentBook_->bookId;
    QDialog dialog(this);
    dialog.setWindowTitle(QString("实体册管理 · #%1《%2》").arg(id).arg(currentBook_->title));
    dialog.resize(800, 470);
    auto *layout = new QVBoxLayout(&dialog);
    auto *inventory = new QLabel(&dialog);
    layout->addWidget(inventory);
    auto *table = new QTableWidget(0, 5, &dialog);
    table->setHorizontalHeaderLabels({"册序", "实体条码", "馆藏位置", "当前状态", "状态更新时间"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table, 1);
    auto *actions = new QHBoxLayout;
    auto *refresh = new QPushButton("刷新库存", &dialog);
    auto *change = new QPushButton("请选择实体册", &dialog);
    actions->addWidget(refresh);
    actions->addStretch();
    actions->addWidget(change);
    layout->addLayout(actions);
    layout->addWidget(new QLabel("登记新册后，请选中对应条码办理上架。", &dialog));
    auto *entry = new QHBoxLayout;
    auto *code = new QLineEdit(&dialog);
    auto *location = new QLineEdit(&dialog);
    code->setPlaceholderText("唯一条码（必填）");
    location->setPlaceholderText("馆藏位置");
    auto *add = new QPushButton("登记新册", &dialog);
    entry->addWidget(code);
    entry->addWidget(location);
    entry->addWidget(add);
    layout->addLayout(entry);
    auto *feedback = new QLabel(&dialog);
    feedback->setTextFormat(Qt::PlainText);
    feedback->setWordWrap(true);
    layout->addWidget(feedback);
    auto *close = new QPushButton("返回书目", &dialog);
    layout->addWidget(close, 0, Qt::AlignRight);
    for (auto *button : {add, change, refresh, close}) button->setAutoDefault(false);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);

    QList<library::CopyInfo> copies;
    auto selected = [&]() -> const library::CopyInfo * {
        int row = table->currentRow();
        if (row < 0 || row >= copies.size() || !table->selectionModel()->isRowSelected(row))
            return nullptr;
        return &copies.at(row);
    };
    auto updateAction = [&] {
        const auto *copy = selected();
        bool down = copy && copy->status == "在架";
        bool up = copy && (copy->status == "已下架" || copy->status == "待上架");
        change->setEnabled(up || down);
        change->setText(up ? "上架选中册" : down ? "下架选中册" :
                        copy ? "当前状态不可操作" : "请选择实体册");
    };
    connect(table, &QTableWidget::itemSelectionChanged, &dialog, updateAction);
    connect(table, &QTableWidget::currentCellChanged, &dialog, updateAction);
    auto reload = [&](const QString &focusCode, QString message) {
        table->setRowCount(0);
        copies.clear();
        updateAction();
        auto detail = service_->getBookDetail(id);
        if (detail.data) {
            const auto &stock = detail.data->inventory;
            inventory->setText(QString("总藏 %1 册    可借 %2    已预订 %3    已借出 %4    待上架 %5    已下架 %6")
                .arg(stock.total).arg(stock.available).arg(stock.reserved).arg(stock.borrowed)
                .arg(detail.data->pendingShelving).arg(detail.data->removedFromShelf));
        } else {
            inventory->setText("库存读取失败，" + detail.message);
        }
        auto result = service_->listCopies(id);
        if (!result.data) {
            feedback->setText(message + " 实体册清单读取失败，" + result.message);
            return;
        }
        copies = *result.data;
        table->setRowCount(copies.size());
        for (int i = 0; i < copies.size(); ++i) {
            const auto &copy = copies.at(i);
            const QStringList cells{QString::number(copy.copyNo), copy.barcode, copy.location,
                                    copy.status, copy.statusAt.toString("yyyy-MM-dd HH:mm")};
            for (int j = 0; j < cells.size(); ++j)
                table->setItem(i, j, new QTableWidgetItem(cells[j]));
            if (copy.barcode == focusCode) {
                table->setCurrentCell(i, 0);
                table->scrollToItem(table->item(i, 0));
            }
        }
        if (copies.isEmpty()) message += " 暂无实体册，请在下方登记。";
        feedback->setText(message.trimmed());
    };
    connect(refresh, &QPushButton::clicked, &dialog, [&] { reload({}, {}); });
    connect(add, &QPushButton::clicked, &dialog, [&] {
        const auto barcode = code->text().trimmed();
        const auto place = location->text().trimmed();
        if (barcode.isEmpty() || barcode.size() > 50 || place.toUcs4().size() > 100) {
            feedback->setText("请填写 1 至 50 个字符的条码，馆藏位置最多 100 字。");
            return;
        }
        add->setEnabled(false);
        auto result = service_->registerCopy(id, barcode, place);
        if (result.data) {
            code->clear();
            reload(barcode, QString("已登记第 %1 册，条码 %2，待上架。").arg(result.data->copyNo).arg(barcode));
            code->setFocus();
        } else {
            feedback->setText(result.message);
        }
        add->setEnabled(true);
    });
    connect(change, &QPushButton::clicked, &dialog, [&] {
        if (!selected()) return;
        const auto copy = *selected();
        const bool down = copy.status == "在架";
        const QString action = down ? "下架" : "上架";
        QMessageBox prompt(QMessageBox::Question, "确认" + action,
            QString("确认%1《%2》第 %3 册？\n条码 %4\n位置 %5")
                .arg(action, copy.title).arg(copy.copyNo).arg(copy.barcode, copy.location),
            QMessageBox::NoButton, &dialog);
        prompt.setTextFormat(Qt::PlainText);
        auto *back = prompt.addButton("返回", QMessageBox::RejectRole);
        auto *confirm = prompt.addButton("确认" + action, QMessageBox::AcceptRole);
        prompt.setDefaultButton(back);
        prompt.exec();
        if (prompt.clickedButton() != confirm) return;
        change->setEnabled(false);
        auto result = down ? service_->removeCopyFromShelf(copy.barcode) : service_->shelveCopy(copy.barcode);
        reload({}, result.data ? QString("%1 已%2。").arg(copy.barcode, action) : result.message);
    });
    reload({}, {});
    dialog.exec();
    clearCounterPreview();
    refreshCurrentBook();
    refreshPendingShelving();
}
