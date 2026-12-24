#pragma once

#include "library.h"

#include <QMainWindow>
#include <QSqlDatabase>
#include <memory>
#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QPlainTextEdit;
class QSpinBox;
class QGroupBox;
class QStackedWidget;

class MainWindow final : public QMainWindow {
public:
    MainWindow();
    ~MainWindow() override;

private:
    friend class ReaderScene;
    class ReaderScene *readerScene_ = nullptr;
    void buildShell();
    void syncShell();
    void showEntry();
    void enterWorkspace();
    void navigate(int index);
    void openBook(library::Id id);
    void refreshHome();
    void loadCollection(int index);
    QStackedWidget *screens_ = nullptr, *pages_ = nullptr;
    QWidget *welcome_ = nullptr, *credentials_ = nullptr, *setup_ = nullptr, *workspace_ = nullptr;
    QLabel *loginHeading_ = nullptr, *pageTitle_ = nullptr, *pageEnglish_ = nullptr;
    QLabel *motto_ = nullptr, *tagline_ = nullptr, *homeSummary_ = nullptr, *featured_ = nullptr;
    QPushButton *homeLink_ = nullptr, *featureLink_ = nullptr, *settings_ = nullptr;
    QLineEdit *homeSearch_ = nullptr;
    QList<QPushButton *> menu_;
    QListWidget *collection_ = nullptr;
    QPlainTextEdit *collectionDetail_ = nullptr;
    QComboBox *categories_ = nullptr;
    QPushButton *collectionLink_ = nullptr;
    library::Id featuredId_ = 0;
    void connectDatabase();
    void disconnectDatabase();
    void login();
    void logout();
    void search(int page = 1);
    int catalogPage_ = 1;
    QLabel *catalogCount_ = nullptr;
    QPushButton *catalogPrev_ = nullptr, *catalogNext_ = nullptr;
    void showDetail(QListWidgetItem *item);
    void updateBookAction();
    void performBookAction();
    void submitReservation(library::Id bookId);
    void refreshCurrentBook();
    void editCatalogBook(bool create);
    void manageCopies();
    void manageReaders();
    QPushButton *readersButton_ = nullptr;
    void refreshMyRequests();
    void showRequest(QListWidgetItem *item);
    void cancelSelectedRequest();
    void refreshReaderActivity();
    void showActivity(QListWidgetItem *item);
    void refreshPendingShelving();
    void showPendingCopy(QListWidgetItem *item);
    void shelveSelectedCopy();
    void previewCounterBorrow();
    void previewCounterReturn();
    void confirmCounterAction();
    void clearCounterPreview();
    void refreshAdminLoans();
    void showAdminLoan(QListWidgetItem *item);
    void setFeedback(const QString &message, bool error = false);
    void updateControls();

    std::optional<QSqlDatabase> database_;
    std::unique_ptr<library::LibraryService> service_;
    QString connectionName_;

    QGroupBox *connectionGroup_ = nullptr;
    QLineEdit *host_ = nullptr;
    QSpinBox *port_ = nullptr;
    QLineEdit *databaseName_ = nullptr;
    QLineEdit *databaseUser_ = nullptr;
    QLineEdit *databasePassword_ = nullptr;
    QPushButton *connectButton_ = nullptr;
    QPushButton *disconnectButton_ = nullptr;
    QLabel *driverStatus_ = nullptr;

    QGroupBox *loginGroup_ = nullptr;
    QComboBox *role_ = nullptr;
    QLineEdit *account_ = nullptr;
    QLineEdit *password_ = nullptr;
    QPushButton *loginButton_ = nullptr;
    QPushButton *logoutButton_ = nullptr;
    QLabel *identity_ = nullptr;

    QGroupBox *catalogGroup_ = nullptr;
    QPushButton *addBookButton_ = nullptr;
    QPushButton *editBookButton_ = nullptr;
    QPushButton *copiesButton_ = nullptr;
    QLineEdit *keyword_ = nullptr;
    QPushButton *searchButton_ = nullptr;
    QListWidget *results_ = nullptr;
    QPlainTextEdit *detail_ = nullptr;
    QPushButton *bookActionButton_ = nullptr;
    QLabel *bookActionHint_ = nullptr;
    std::optional<library::BookDetail> currentBook_;

    QGroupBox *requestsGroup_ = nullptr;
    QListWidget *requests_ = nullptr;
    QPlainTextEdit *requestDetail_ = nullptr;
    QPushButton *refreshRequestsButton_ = nullptr;
    QPushButton *cancelRequestButton_ = nullptr;
    library::MyReservations myRequests_;
    library::Id selectedRequestId_ = 0;
    int selectedRequestKind_ = -1; // 0: reservation; 1: waitlist
    QString selectedRequestStatus_;
    QString selectedRequestTitle_;

    QGroupBox *readerLoansGroup_ = nullptr;
    QLabel *loanSummary_ = nullptr;
    QComboBox *activityFilter_ = nullptr;
    QPushButton *refreshActivityButton_ = nullptr;
    QPushButton *previousActivityButton_ = nullptr;
    QPushButton *nextActivityButton_ = nullptr;
    QLabel *activityPageLabel_ = nullptr;
    QListWidget *activityRows_ = nullptr;
    QPlainTextEdit *activityDetail_ = nullptr;
    int activityPage_ = 1;
    quint64 activityTotal_ = 0;
    QList<library::ActivityRow> activityData_;

    QGroupBox *adminShelfGroup_ = nullptr;
    QLineEdit *shelfKeyword_ = nullptr;
    QPushButton *refreshShelfButton_ = nullptr;
    QPushButton *shelveButton_ = nullptr;
    QListWidget *pendingCopies_ = nullptr;
    QPlainTextEdit *pendingCopyDetail_ = nullptr;
    QList<library::CopyInfo> pendingCopyData_;
    QString selectedBarcode_;

    enum class CounterMode { None, Borrow, Return };
    QGroupBox *counterGroup_ = nullptr;
    QLineEdit *counterAccount_ = nullptr;
    QLineEdit *counterBarcode_ = nullptr;
    QPlainTextEdit *counterPreview_ = nullptr;
    QPushButton *previewBorrowButton_ = nullptr;
    QPushButton *previewReturnButton_ = nullptr;
    QPushButton *confirmCounterButton_ = nullptr;
    CounterMode counterMode_ = CounterMode::None;
    QString verifiedAccount_;
    QString verifiedBarcode_;
    library::Id verifiedBookId_ = 0;
    library::Id verifiedLoanId_ = 0;

    QGroupBox *adminLoansGroup_ = nullptr;
    QLineEdit *loansAccount_ = nullptr;
    QLineEdit *loansTitle_ = nullptr;
    QLineEdit *loansBarcode_ = nullptr;
    QComboBox *loansScope_ = nullptr;
    QPushButton *searchLoansButton_ = nullptr;
    QListWidget *adminLoanRows_ = nullptr;
    QPlainTextEdit *adminLoanDetail_ = nullptr;
    QList<library::LoanInfo> adminLoanData_;
    QLabel *feedback_ = nullptr;
};
