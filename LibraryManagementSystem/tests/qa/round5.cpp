#include <future>
#include <QQmlExpression>
#include <QQmlContext>
#include <QtWidgets>
#include <QtSql>
#include <QQuickStyle>
#include <QQuickWidget>
#include "library.h"
#define private public
#include "src/main_window.h"
#undef private
#include "src/reader_scene.h"
using M=QVariantMap;
int main(int argc,char**argv){
 qInstallMessageHandler([](QtMsgType,const QMessageLogContext&,const QString&m){fprintf(stderr,"%s\n",m.toUtf8().constData());fflush(stderr);});
 QApplication app(argc,argv);QQuickStyle::setStyle("Basic");
 MainWindow w;
 auto r=w.readerScene_;
 auto check=[](QString label,bool pass){qInfo().noquote()<<label<<(pass?"PASS":"FAIL");if(!pass)exit(2);};
 check("qml",r->findChild<QQuickWidget*>()->status()==QQuickWidget::Ready);
 QString dir=QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA"))+"/SysuLibraryQA";
 QFile f(dir+"/qa.ini");if(!f.open(QIODevice::ReadOnly))return 4;
 QString key=QString::fromUtf8(f.readAll()).section("password=",1).trimmed();
 w.host_->setText("127.0.0.1");w.port_->setValue(13306);w.databaseUser_->setText("library_qa");
 auto db=[&](QString name,QString pw,bool ok){
 w.databaseName_->setText(name);w.databasePassword_->setText(pw);w.connectDatabase();
 qInfo().noquote()<<w.driverStatus_->text();check("db",bool(w.service_)==ok);};
 if(argc>1){db("libraryqa",key,false);return 0;}
 db("libraryqa","invalid",false);db("libraryqa_missing",key,false);db("libraryqa",key,true);
 auto sql=[&](QString s){QSqlQuery q(*w.database_);if(!q.exec(s)){qWarning()<<q.lastError();exit(3);}return q.next()?q.value(0).toString():QString();};
 check("isolated",QDir::fromNativeSeparators(sql("select @@datadir")).compare(dir+"/data/",Qt::CaseInsensitive)==0 && sql("select database()")=="libraryqa" && sql("select @@port")=="13306");
 auto call=[&](QString op,M args=M{},bool ok=true){auto m=r->request(op,args);if(m.contains("error"))qInfo()<<op<<m["error"];if(m.contains("error")==ok)exit(5);return m;};
 QString A="202601001",B="202601002";
 auto auth=[&](QString a,int mode,QString pw,bool ok){w.role_->setCurrentIndex(mode);r->signIn();auto err=r->authenticate(a,pw);qInfo()<<a<<err;check("auth",err.isEmpty()==ok && w.password_->text().isEmpty() && bool(w.service_->session())==ok);};
 auto login=[&](QString a){if(w.service_->session()){r->exitReader(true);call("home",{},false);}auth(a,a=="1",a=="1"?"admin123":"reader123",true);qInfo()<<w.identity_->text();call("home");};
 QString C="202601003",T="T2026001",admin="1";
 auto sid=[&](int n){return QString::number(n);};
 auto by=[](int n){return M{{"id",n}};};
 auto loan=[&](QString code){return sql("select 借阅ID from 借阅信息表 where 实体书ID='"+code+"' and 实际归还时间 is null").toInt();};
 auto avail=[&](int n,QString x){QString a=sql("select concat_ws(',',可借出数,被预订数,已借出数,未上架数) from 图书信息表 where 书目ID="+sid(n));check("stock "+sid(n)+" "+a,a==x);};
 auto borrow=[&](int n,QString code,QString who,bool ok=true){M m{{"account",who},{"code",code},{"id",n}};call("checkout",m,ok);return loan(code);};
 auto ret=[&](QString code,QString who,bool twice=false){int i=loan(code);check("open "+code,i>0);M m{{"id",i},{"code",code},{"account",who}};call("checkin",m);if(twice)call("checkin",m,false);check("returned "+code,!loan(code)&&sql("select 状态 from 实体书表 where 唯一条形码='"+code+"'")=="待上架"&&sql("select 归还渠道 from 借阅信息表 where 实际归还时间 is not null and 借阅ID="+sid(i))=="柜台");};
 auto shelf=[&](QString c){call("shelve",{{"code",c}});};
 auto days=[&](int i,int d,int t){check("loan "+sid(i)+" days "+sid(d),sql("select concat(timestampdiff(second,借出时间,应还时间),',',续借次数) from 借阅信息表 where 借阅ID="+sid(i))==sid(86400*d)+","+sid(t));};
 auto stage=qEnvironmentVariable("QA_STAGE");
using namespace library;
 QString aa="202601011",bb="202601012";
 auto audit=[&](){
 check("inventory",sql("select count(*) from 图书信息表 b where 可借出数+被预订数<>(select count(*) from 实体书表 c where c.书目ID=b.书目ID and 状态='在架') or 已借出数<>(select count(*) from 实体书表 c where c.书目ID=b.书目ID and 状态='已借出') or 未上架数<>(select count(*) from 实体书表 c where c.书目ID=b.书目ID and 状态 in ('待上架','已下架')) or 被预订数<>(select count(*) from 预约信息表 r where r.书目ID=b.书目ID and 预约状态='待取书')")=="0");
 check("copies",sql("select count(*) from 实体书表 c where (状态='已借出')<>(select count(*) from 借阅信息表 l where l.实体书ID=c.唯一条形码 and 实际归还时间 is null)")=="0");
 check("links",sql("select count(*) from 预约信息表 r where (预约状态='已取书')<>(select count(*) from 借阅信息表 l join 实体书表 c on l.实体书ID=c.唯一条形码 where l.关联预约ID=r.预约ID and l.读者ID=r.读者ID and c.书目ID=r.书目ID)")=="0");
 };
 auto race=[&](int n,int id=0){
 QSemaphore ready,go;
 auto worker=[&](int side){ QEventLoop threadLoop;
 auto con=library::openDatabase({"127.0.0.1",13306,"libraryqa","library_qa",key});if(!con.data)exit(6);
 auto name=con.data->connectionName();int result=-1;
 {
 LibraryService svc(*con.data);QString code=n==88?(side?"18-1":"17-1"):"12-1";
 bool ok=true;
 if(n==85)ok=svc.loginReader(side?bb:aa,"reader123").data.has_value();
 else if(!side||n==89)ok=svc.loginAdmin(1+side,"admin123").data.has_value();
 if(n==86||n==88){if(side){auto p=svc.previewKioskLoan(aa,code);ok=ok&&p.data&&p.data->canBorrow;}else ok=ok&&svc.findCounterReader(aa).data&&svc.listCopies(n==86?12:17).data;}
 if(n==87){auto p=side?svc.previewKioskReturn(aa,code):svc.findOpenLoanByBarcode(code);ok=ok&&p.data&&p.data->loanId==unsigned(id);}
 if(n==89)ok=ok&&svc.listPurchaseRequests("QA5双馆员").data->first().decision=="待处理";
 if(!ok)exit(7);
 ready.release();go.acquire();auto start=std::chrono::steady_clock::now();
 auto report=[&](auto res){result=int(res.code);qInfo()<<"QA"<<n<<side<<"start_us"<<std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch()).count()<<"result"<<result<<res.message;};
 if(n==85)report(svc.reserveBook(52));
 if(n==86||n==88)report(side?svc.borrowAtKiosk(aa,code):svc.borrowAtCounter(aa,code,n==86?12:17));
 if(n==87)report(side?svc.returnAtKiosk(aa,code):svc.returnAtCounter(code,id));
 if(n==89)report(svc.setPurchaseDecision(id,!side));
 }
 con.data.reset();QSqlDatabase::removeDatabase(name);return result;};
 auto a=std::async(std::launch::async,worker,0);auto b=std::async(std::launch::async,worker,1);
 if(!ready.tryAcquire(2,20000))exit(8);go.release(2);int x=a.get(),y=b.get();audit();check("QA"+sid(n)+" single winner",(x==0)!=(y==0));return x==0?0:1;};
 audit();
 if(stage=="race5"){
 for(int loop=0;loop<3;loop++){
 avail(52,"1,0,0,0");int who=race(85);avail(52,"0,1,0,0");login(who?aa:bb);call("queue",by(52));int q=sql("select 排队ID from 排队信息表 where 书目ID=52 and 排队状态='排队中'").toInt();call("cancelQueue",by(q));login(who?bb:aa);call("cancel",by(sql("select 预约ID from 预约信息表 where 书目ID=52 and 预约状态='待取书'").toInt()));
 login(admin);call("previewBorrow",{{"account",aa},{"id",12},{"code","12-1"}});race(86);avail(12,"3,0,1,0");int i=loan("12-1");check("loan",i>0);race(87,i);avail(12,"3,0,0,1");check("returned",loan("12-1")==0);shelf("12-1");avail(12,"4,0,0,0");
 }
 }
 if(stage=="limit5"){
 login(admin);for(int n=13;n<=16;n++)borrow(n,sid(n)+"-1",aa);int winner=race(88);check("limit",sql("select count(*) from 借阅信息表 where 读者ID=11 and 实际归还时间 is null")=="5");avail(17+winner,"3,0,1,0");avail(18-winner,"4,0,0,0");
 for(int n=13;n<=18;n++){QString c=sid(n)+"-1";if(loan(c)){ret(c,aa);shelf(c);}}
 }
 if(stage=="decision5"){
 login(aa);call("purchase",{{"title","QA5双馆员"},{"reason","并发决策"}});login(admin);int i=sql("select 荐购ID from 荐购信息表 where 荐购书名='QA5双馆员'").toInt();int who=race(89,i);auto d=sql("select 处理状态 from 荐购信息表 where 荐购ID="+sid(i));check("decision "+d,d==(who?"未采纳":"已采纳"));
 }
 if(stage=="seed5"){
 login(admin);borrow(19,"19-1",aa);login(aa);auto x=call("reserve",by(20));qInfo()<<"reserve"<<x["id"];call("favorite",{{"id",20},{"value",true}});avail(19,"3,0,1,0");avail(20,"3,1,0,0");
 }
 M request{{"account",bb},{"id",21},{"code","21-1"}};
 if(stage=="offline5"){
 login(admin);call("previewBorrow",request);qInfo()<<"PREVIEW READY";QProcess stop;stop.start("pwsh.exe",{"-NoProfile","-File","LibraryManagementSystem/docs/QA/qa-db.ps1","Stop"});if(!stop.waitForFinished(30000)||stop.exitCode())exit(9);qInfo()<<"stopped";call("checkout",request,false);qInfo()<<"DONE";return 0;
 }
 if(stage=="resume5"){
 login(admin);check("offline atomic",loan("21-1")==0);avail(21,"4,0,0,0");avail(19,"3,0,1,0");avail(20,"3,1,0,0");
 check("saved admin",call("announcements",{})["total"].toInt()==10&&call("suggestions",{{"query","QA5双馆员"}})["total"].toInt()==1);
 login(A);check("messages",call("messages",{})["items"].toList().size()>=2);
 login(aa);auto profile=call("profile",{});qInfo()<<profile;check("persistent",profile["borrowed"].toInt()==1&&profile["pending"].toInt()==1&&profile["saved"].toInt()==1);
 call("cancel",by(sql("select 预约ID from 预约信息表 where 书目ID=20 and 预约状态='待取书'").toInt()));call("favorite",{{"id",20},{"value",false}});
 login(admin);ret("19-1",aa);shelf("19-1");call("previewBorrow",request);call("checkout",request);check("retry",loan("21-1")>0);ret("21-1",bb);shelf("21-1");
 }
 audit();qInfo()<<"DONE"<<stage;return 0;
}
