#pragma once

#include "library.h"
#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>

class QVBoxLayout;
class QLineEdit;
class QLabel;
class QPushButton;
class QStackedWidget;

class KioskWindow : public QWidget {
public:
    explicit KioskWindow(const QSqlDatabase &db);
    ~KioskWindow() override;
protected:
    bool eventFilter(QObject *target, QEvent *event) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    enum Page { Entry, Review, Receipt, Help, Home };
    library::LibraryService service;
    bool borrowing = true;
    bool submitting = false;
    bool late = false;
    QString returnTitle;
    QTimer ticker;
    QTimer confirmDelay;
    QElapsedTimer idle;
    QStackedWidget *pages;
    QPushButton *borrowTab, *returnTab, *preview, *confirm, *done, *help;
    QLineEdit *account, *barcode;
    QLabel *privacy, *identity, *hint, *reviewNote, *receiptNote;
    QLabel *reviewTitle, *receiptTitle;
    QWidget *reviewRows, *receiptRows;

    bool light = false;
    QPushButton *reset, *theme;
    bool helpFromEntry = false;
    QLabel *bookTitle;
    QWidget *makeHome();
    void restyle();
    QRect frame() const;
    QWidget *makeForm();
    QWidget *makeReview(bool receipt);
    QWidget *makeHelp();
    void chooseMode(bool borrow);
    void resetKioskForm();
    void showEntry();
    void updateClock();
    void showHint(const QString &error = {});
    bool identify();
    void previewBook();
    void submit();
    void fail(const QString &reason);
    void displayReceipt(const QString &note);
};
