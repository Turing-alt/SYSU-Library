#pragma once
#include <QWidget>
#include <QIcon>

enum class Mark { Book, Borrow, Return, Card, Barcode, Help, Reset, Lock, Arrow, Check };
QIcon lineIcon(Mark shape, QColor color = QColor("#dfc08c"));

class BookArt : public QWidget {
public:
    explicit BookArt(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QPixmap illustration;
};
