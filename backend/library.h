#pragma once
#include <QSqlDatabase>
#include <QDateTime>
#include <QList>
#include <QString>
#include <optional>

class QSqlQuery;

namespace library {
using Id = quint32;
enum class Error { None, InvalidInput, DriverMissing, DatabaseError, WrongPasswordOrAccount,
                   Forbidden, NotFound, NoStock, DuplicateRequest, StockAvailable,
                   LimitReached, Mismatch, ReservationExpired, AlreadyProcessed, CopyUnavailable, BorrowRestricted,
                   PreviewRequired, ReservationChanged, AlreadyCatalogued, WaitlistActive, LoanOverdue };
template<class T> struct Result {
    std::optional<T> data;
    Error code = Error::None;
    QString message;
};
struct DbConfig {
    QString host;
    int port = 3306;
    QString database, user, password;
};
// 调用者拥有连接，用完后先释放服务、查询和连接句柄，再 removeDatabase。
Result<QSqlDatabase> openDatabase(const DbConfig &config);

enum class Role { Reader, Admin };
struct Session {
    Role role;
    Id id;
    QString name, readerType;
};

struct Inventory {
    quint32 available = 0;
    quint32 reserved = 0;
    quint32 unshelved = 0;
    quint32 borrowed = 0;
    quint64 total = 0;
};

// 搜索列表和详情共用的书目信息。
struct BookCard {
    Id bookId = 0;
    QString title, author, publisher, category, coverPath;
    Inventory inventory;
    QString englishTitle;
    std::optional<int> publicationYear, pageCount;
    QDateTime favoritedAt; // Populated only by getMyFavorites().
};

// 馆员可以编辑的书目资料，库存由登记、上架和借还操作维护。
struct BookForm {
    QString title, author, isbn, publisher, category, synopsis, coverPath;
    QString englishTitle;
    std::optional<int> publicationYear, pageCount;
};

enum class BookAction { None, Reserve, ViewReceipt, JoinWaitlist, PurchaseRequest };

struct BookDetail : BookCard {
    QString isbn, synopsis;
    quint32 pendingShelving = 0;
    quint32 removedFromShelf = 0;
    std::optional<Id> reservationId;
    BookAction action = BookAction::None;
    QString unavailableReason;
};

struct CopyInfo {
    Id bookId = 0;
    QString title;
    Id copyNo = 0;
    QString barcode, location, status;
    QDateTime statusAt;
    QString pendingSource;  // 待上架清单填写“新登记”或“归还”。
};

struct ShelfResult {
    CopyInfo copy;
    Inventory inventory;
};

template<class T> struct Page {
    QList<T> items;
    quint64 total = 0;
    int page = 1;
    int pageSize = 0;
};

struct ReservationInfo {
    Id reservationId, bookId, readerId, queueId;
    QDateTime allocatedAt, expiresAt;
    QString status;
};

struct ReservationReceipt : ReservationInfo {
    QString title, readerName;
};

struct QueueInfo {
    Id queueId = 0, bookId = 0, readerId = 0;
    QString title, status;
    QDateTime joinedAt, finishedAt;
    std::optional<quint64> position;
    std::optional<Id> reservationId;
    QDateTime expiresAt;
};

struct MyReservations {
    QList<ReservationReceipt> reservations;
    QList<QueueInfo> queues;
};

enum class BorrowChannel { Kiosk, Counter, Pickup };
enum class ReturnChannel { Kiosk, Counter };

struct BorrowEligibility {
    QString readerType, readerName, accountNo;
    int borrowed = 0, limit = 0, days = 0;
};

struct CounterReader : BorrowEligibility {
    Id readerId = 0;
    QString accountStatus, reason;
    Error restriction = Error::None;
    int unresolvedOverdue = 0;
};

struct CirculationBooks {
    QList<BookCard> books;
    std::optional<QString> matchedBarcode;
    quint64 total = 0;
};

enum class DeskTab { Checkout, Checkin, Overdue };
struct DeskRow {
    Id readerId = 0;
    QString readerName, accountNo, barcode;
    std::optional<Id> reservationId, loanId;
    QDateTime allocatedAt, expiresAt, borrowedAt, dueAt;
    bool overdue = false;
};

struct DeskPage : Page<DeskRow> {
    BookCard book;
    std::optional<QString> barcode;
    DeskTab tab = DeskTab::Checkout;
    quint64 checkoutCount = 0, checkinCount = 0, overdueCount = 0;
    bool canBorrowOnsite = false;
    QString reason;
};

struct ReservationDetail : ReservationReceipt {
    QString accountNo;
};

struct ReaderIdentity {
    Id readerId = 0;
    QString accountNo, name, accountStatus, readerType;
};

struct KioskLoanPreview {
    ReaderIdentity reader;
    Id bookId = 0;
    QString title, barcode, copyStatus;
    std::optional<Id> reservationId;
    bool canBorrow = false;
    int borrowed = 0, limit = 0, days = 0;
};

struct LoanInfo {
    Id loanId = 0, bookId = 0, readerId = 0;
    QString title, barcode, readerName, accountNo;
    QDateTime borrowedAt, dueAt, returnedAt;
    BorrowChannel borrowChannel;
    std::optional<ReturnChannel> returnChannel;
    std::optional<Id> reservationId;
    bool overdue = false;
    int renewalCount = 0;
};
struct RenewalReceipt {
    Id loanId;
    QDateTime dueAt;
    int renewalCount;
};
struct ReminderReceipt {
    Id loanId;
    QDateTime sentAt, nextAllowedAt;
};

enum class LoanScope { All, Open, Overdue, Returned };
enum class LoanDateField { Borrowed, Returned };
struct LoanFilter {
    QString accountNo, title, barcode;
    std::optional<Id> bookId;
    LoanScope scope = LoanScope::All;
    std::optional<BorrowChannel> borrowChannel;
    std::optional<ReturnChannel> returnChannel;
    LoanDateField dateField = LoanDateField::Borrowed;
    std::optional<QDate> from, through;
};
struct BookLoanCount {
    Id bookId = 0;
    QString title;
    quint64 count = 0;
    QString author;
};
struct LoanStatistics {
    QDate from, through;
    quint64 borrowed = 0, returned = 0;
    quint64 kioskBorrowed = 0, counterBorrowed = 0, pickupBorrowed = 0;
    quint64 kioskReturned = 0, counterReturned = 0;
    quint64 open = 0, overdue = 0;
    QList<BookLoanCount> ranking;
};
enum class ActivityTab { All, Pending, OnLoan, Overdue, Returned };
enum class RecordKind { Reservation, Loan };
struct ActivityRow {
    RecordKind recordKind;
    Id recordId = 0, bookId = 0;
    QString title, status, barcode;
    QDateTime allocatedAt, expiresAt, borrowedAt, dueAt, returnedAt;
    int renewalCount = 0;
};
struct LoanSummary {
    int borrowLimit = 0;
    quint64 borrowedCount = 0, overdueCount = 0, pendingPickupCount = 0;
};

struct RequestForm {
    QString title, author, isbn, reason;
};
struct RequestInfo : RequestForm {
    Id requestId = 0, readerId = 0;
    QString readerName, reply;
    bool replied = false;
    QString decision;
    QDateTime submittedAt;
    std::optional<Id> bookId;
    bool notified = false;
};
struct PersonalMessage {
    Id messageId = 0, bookId = 0;
    QString type, title, body;
    QDateTime sentAt;
    bool isRead = false;
    std::optional<Id> reservationId, requestId, loanId;
};
struct NoticeOptions {
    QString start, end, department, links;
};
struct NoticeInfo {
    Id noticeId = 0;
    QString title, body;
    QDateTime publishedAt;
    std::optional<Id> publisherId;  // 升级前的公告可能未记录发布人。
    QString publisherName;
    NoticeOptions options;
    QString pinState;
    bool unread=false;
    quint64 revision=0;
};
enum class ReplyFilter { All, Unreplied, Replied };

struct ReturnReceipt {
    Id loanId = 0;
    QString barcode, copyStatus;
    QDateTime returnedAt;
    ReturnChannel returnChannel;
    Inventory inventory;
};

struct ReservationRefresh {
    qint64 books = 0, expired = 0, allocated = 0;
};

class LibraryService {
public:
    explicit LibraryService(const QSqlDatabase &connection, int waitlistHours = 24)
        : db(connection), waitlistPickupHours(waitlistHours) {}
    Result<Session> loginReader(const QString &accountNo, const QString &password);
    Result<Session> loginAdmin(Id adminId, const QString &password);
    void logout();
    const std::optional<Session> &session() const { return current; }
    Result<Page<BookCard>> searchBooks(const QString &keyword, int page, int pageSize);
    Result<BookDetail> getBookDetail(Id bookId);
    Result<QList<CopyInfo>> listCopies(Id bookId);
    Result<QList<BookCard>> getRecommendedBooks(int limit = 6);
    Result<QList<BookCard>> getPersonalizedBooks(int limit = 6);
    Result<QList<BookCard>> getRelatedBooks(Id bookId, int limit = 4);
    Result<BookDetail> addBook(const BookForm &form);
    Result<BookDetail> updateBook(Id bookId, const BookForm &form);
    Result<CopyInfo> registerCopy(Id bookId, const QString &barcode, const QString &location);
    Result<QList<CopyInfo>> listPendingShelving(const QString &keyword = {});
    Result<ReservationRefresh> refreshExpiredReservations();
    Result<ReservationRefresh> startReservationMaintenance();
    Result<ShelfResult> shelveCopy(const QString &barcode);
    Result<ShelfResult> removeCopyFromShelf(const QString &barcode);
    Result<ReservationReceipt> reserveBook(Id bookId);
    Result<ReservationReceipt> getMyReservationReceipt(Id reservationId);
    Result<ReservationReceipt> cancelReservation(Id reservationId);
    Result<QueueInfo> joinWaitlist(Id bookId);
    Result<QueueInfo> cancelWaitlist(Id queueId);
    Result<MyReservations> getMyReservations();
    Result<qint64> liftBorrowRestriction(Id readerId);
    // 在指定书目面板办理时，界面可自动带上书目 ID，防止扫错书。
    Result<LoanInfo> borrowAtCounter(const QString &accountNo, const QString &barcode,
                                     std::optional<Id> expectedBookId = {}, std::optional<Id> expectedReservationId = {});
    Result<ReaderIdentity> findKioskReader(const QString &accountNo);
    Result<KioskLoanPreview> previewKioskLoan(const QString &accountNo, const QString &barcode);
    Result<LoanInfo> borrowAtKiosk(const QString &accountNo, const QString &barcode);
    Result<LoanInfo> previewKioskReturn(const QString &accountNo, const QString &barcode);
    Result<ReturnReceipt> returnAtKiosk(const QString &accountNo, const QString &barcode);
    void clearKioskPreview() { pendingKiosk.reset(); }
    Result<CirculationBooks> findCirculationBooks(const QString &keyword, int page = 1, int pageSize = 10);
    Result<DeskPage> getCirculationDesk(Id bookId, std::optional<QString> barcode, DeskTab tab,
                                        int page, int pageSize = 10);
    Result<CounterReader> findCounterReader(const QString &accountNo);
    Result<QList<ReaderIdentity>> searchReaders(const QString &keyword);
    Result<Id> registerReader(const QString &account, const QString &name,
                              const QString &type, const QString &password);
    Result<Id> updateReader(const ReaderIdentity &original, const QString &name,
                            const QString &type, const QString &status);
    Result<LoanInfo> findOpenLoanByBarcode(const QString &barcode);
    Result<ReturnReceipt> returnAtCounter(const QString &barcode, Id expectedLoanId);
    Result<ReservationDetail> getReservationDetail(Id reservationId);
    Result<QList<LoanInfo>> getMyLoans(LoanScope scope = LoanScope::All);
    Result<Page<ActivityRow>> getMyActivity(ActivityTab tab = ActivityTab::All, int page = 1, int pageSize = 10);
    Result<LoanSummary> getMyLoanSummary();
    Result<bool> setFavorite(Id bookId, bool favorite);
    Result<bool> isFavorite(Id bookId);
    Result<QList<BookCard>> getMyFavorites();
    Result<RequestInfo> submitPurchaseRequest(const RequestForm &form);
    Result<QList<RequestInfo>> getMyPurchaseRequests();
    Result<QList<RequestInfo>> listPurchaseRequests(const QString &keyword = {}, ReplyFilter filter = ReplyFilter::All);
    Result<RequestInfo> replyToPurchaseRequest(Id requestId, const QString &reply);
    Result<RequestInfo> setPurchaseDecision(Id requestId, bool accepted);
    Result<RequestInfo> bindPurchaseRequestToBook(Id requestId, Id bookId);
    Result<QList<PersonalMessage>> getMyMessages();
    Result<quint64> getUnreadMessageCount();
    Result<qint64> markMessageAsRead(Id messageId);
    Result<qint64> markAllMessagesAsRead();
    Result<NoticeInfo> publishAnnouncement(const QString &title, const QString &body);
    Result<NoticeInfo> updateAnnouncement(Id noticeId, const QString &title, const QString &body);
    Result<Id> markNoticeRead(Id id, quint64 revision);
    Result<NoticeInfo> saveAnnouncement(std::optional<Id> noticeId, const QString &title, const QString &body,
                                        std::optional<NoticeOptions> options);
    Result<QList<NoticeInfo>> listAdminAnnouncements();
    Result<QList<NoticeInfo>> listAnnouncements();
    Result<QList<LoanInfo>> searchLoans(const LoanFilter &filter = {});
    Result<LoanStatistics> getLoanStatistics(QDate from, QDate through);
    // 读者端只展示全馆累计借出前五名。
    Result<QList<BookLoanCount>> getLoanStatistics();
    Result<RenewalReceipt> renewMyLoan(Id loanId);
    Result<ReminderReceipt> sendOverdueReminder(Id loanId);
    Result<Id> deleteAnnouncement(Id noticeId);
private:
    Result<ReservationRefresh> refreshBookReservations(Id bookId);
    Result<BookDetail> readBookDetail(Id bookId);
    Result<Id> requireActiveReader();
    Result<Id> requireReservationReader();
    static const QString eligibleWaiterSql;
    static QString capacitySql(bool lock);
    Result<Id> requireCapacity(Id readerId);
    QDateTime databaseTime(const QVariant &value) const;
    Result<QList<LoanInfo>> readLoans(const LoanFilter &filter, std::optional<Id> readerId);
    Result<NoticeInfo> saveAnnouncement(std::optional<Id> noticeId, const QString &title, const QString &body);
    Result<QList<NoticeInfo>> readAnnouncements(std::optional<Id> noticeId = {});
    Result<Id> sendPersonalMessage(Id readerId, const PersonalMessage &message);
    Result<qint64> notifyArrivals(Id bookId, const QString &title);
    Result<qint64> markRead(std::optional<Id> messageId);
    Result<RequestInfo> finishPurchaseChange(Id requestId);
    Result<QList<RequestInfo>> readPurchaseRequests(std::optional<Id> readerId, const QString &keyword,
                                                   ReplyFilter filter, std::optional<Id> requestId = {});
    static constexpr int studentLimit = 5, staffLimit = 10;
    Result<ReaderIdentity> lookupReaderAccount(const QString &accountNo);
    Result<CounterReader> readReaderStatus(Id readerId);
    Result<LoanInfo> readOpenLoan(const QString &barcode, std::optional<Id> expectedReaderId);
    friend struct LoanCheck;
    Result<CopyInfo> lockLoanCopy(const QString &barcode);
    Result<BorrowEligibility> checkBorrowEligibility(Id readerId);
    Result<LoanInfo> createLoan(Id readerId, const QString &barcode, BorrowChannel channel,
                                std::optional<Id> reservationId = {}, std::optional<Id> expectedBookId = {},
                                const QString &expectedAccountNo = {});
    Result<ReturnReceipt> completeReturn(const QString &barcode, ReturnChannel channel,
                                         std::optional<Id> expectedReaderId = {}, std::optional<Id> expectedLoanId = {},
                                         const QString &expectedAccountNo = {});
    Result<QList<QueueInfo>> readMyQueue(std::optional<Id> queueId = std::nullopt);
    enum class ReservationAction { Reserve, View, Cancel };
    Result<ReservationReceipt> handleReservation(Id id, ReservationAction action);
    Result<ShelfResult> changeShelfStatus(const QString &barcode, bool shelving);
    // 调用方先开始事务并锁住对应书目，两步成功后一起提交。
    Result<qint64> processExpiredReservations(Id bookId);
    Result<QList<ReservationInfo>> allocateWaitlist(Id bookId);
    Result<BookDetail> saveBook(const BookForm &form, std::optional<Id> bookId);
    static BookCard readBookCard(const QSqlQuery &query);
    QSqlDatabase db;
    int waitlistPickupHours;
    std::optional<Session> current;
    struct KioskConfirmation {
        QString accountNo, barcode;
        Id readerId, bookId;
        std::optional<Id> loanId; // 还书时保存原借阅编号，借书时为空。
        std::optional<Id> reservationId = {}; // 自助借书预览时匹配的本人预约。
    };
    std::optional<KioskConfirmation> pendingKiosk;
};
}
