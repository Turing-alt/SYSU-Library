#include <QtWidgets>
#include <QtSql>
#include <QQuickStyle>
#include <QQuickWidget>
#include "library.h"
#define private public
#include "src/main_window.h"
#include "../kiosk/kiosk_window.h"
#undef private
#include "../kiosk/kiosk_window.cpp"
#include "../kiosk/artwork.cpp"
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
 auto db2=library::openDatabase({"127.0.0.1",13306,"libraryqa","library_qa",key});
 check("second connection",db2.data.has_value());
 auto stage=qEnvironmentVariable("QA_STAGE");
 auto first=[&](QString op,M args=M{}){return call(op,args)["items"].toList().value(0).toMap();};
 auto reader=[&](QString a){return first("readers",{{"query",a}});};
 auto status=[&](QString a,QString value){auto old=reader(a);M x=old;x["original"]=old;x["status"]=value;call("changeStatus",x);check(a+" "+value,reader(a)["status"]==value);};
 auto rec=[&](QString code,int tab){auto x=first("records",{{"code",code},{"tab",tab}});qInfo()<<x;return x;};
 if(stage=="extra"){
 login(admin);QString a="QA3R01";auto old=reader(a);
 library::LibraryService other(*db2.data);check("admin2",other.loginAdmin(2,"admin123").data.has_value());
 auto stale=other.searchReaders(a).data->first();
 M m=old;m["original"]=old;m["type"]="学生";call("editReader",m);
 auto conflict=other.updateReader(stale,"冲突样本","学生","正常");qInfo()<<conflict.message;
 auto policy=w.service_->findCounterReader(a);check("student limit",policy.data&&policy.data->limit==5);
 auto now=reader(a);M restore=old;restore["original"]=now;call("editReader",restore);check("two staff",!conflict.data&&now["name"]==old["name"]&&reader(a)["type"]=="教职工");
 KioskWindow entry(*db2.data),review(*db2.data);
 for(auto k:{&entry,&review}){k->show();k->borrowTab->click();k->account->insert(A);k->barcode->insert("1-1");}
 review.preview->click();check("before idle",entry.pages->currentIndex()==entry.Entry&&review.pages->currentIndex()==review.Review);
 QEventLoop loop;QTimer::singleShot(93000,Qt::PreciseTimer,&loop,&QEventLoop::quit);loop.exec();
 for(auto k:{&entry,&review}){k->account->undo();k->barcode->undo();check("90s",k->pages->currentIndex()==k->Home&&k->account->text().isEmpty()&&k->barcode->text().isEmpty()&&k->identity->text().isEmpty()&&k->reviewRows->layout()->count()==0&&k->bookTitle->text().isEmpty());}
 }
 if(stage=="kiosk"){
 KioskWindow k(*db2.data);k.show();
 auto wait=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
 auto clean=[&](){k.account->undo();k.barcode->undo();check("privacy",k.pages->currentIndex()==k.Home&&k.account->text().isEmpty()&&k.barcode->text().isEmpty()&&k.identity->text().isEmpty()&&k.receiptNote->text().isEmpty()&&k.receiptTitle->text().isEmpty()&&k.reviewRows->layout()->count()==0&&k.receiptRows->layout()->count()==0);};
 auto preview=[&](bool br,QString a,QString code,bool ok=true){(br?k.borrowTab:k.returnTab)->click();k.account->insert(a);k.barcode->insert(code);k.preview->click();if(!ok)qInfo()<<k.hint->text();check("preview "+code,k.pages->currentIndex()==(ok?k.Review:k.Entry));};
 auto confirm=[&](){k.confirm->click();check("delay",k.pages->currentIndex()==k.Review);wait(550);k.confirm->click();k.confirm->click();qInfo()<<k.receiptTitle->text()<<k.receiptNote->text();check("receipt",k.pages->currentIndex()==k.Receipt);};
 preview(true,"","",false);k.reset->click();clean();preview(true,"99999","1-1",false);preview(true,A,"xxx",false);
 preview(true,A,"1-1");k.reset->click();clean();preview(true,A,"1-1");k.showEntry();check("back",loan("1-1")==0);k.barcode->setText("1-2");k.preview->click();k.preview->click();confirm();int i=loan("1-2");check("one",i>8&&!loan("1-1"));k.done->click();clean();
 login(admin);auto x=rec("1-2",1);check("self to counter",x["id"].toInt()==i&&x["channel"]=="自助机");ret("1-2",A);shelf("1-2");avail(1,"4,0,0,0");
 int j=borrow(3,"3-1",A);preview(false,B,"3-1",false);check("wrong person",loan("3-1")==j);
 preview(false,A,"3-1");confirm();k.done->click();preview(false,A,"3-1",false);auto y=rec("3-1",3);check("counter to self",y["id"].toInt()==j&&y["returnChannel"]=="自助机");avail(3,"3,0,0,1");shelf("3-1");
 login(A);int ra=call("reserve",by(2))["id"].toInt();login(B);int rb=call("reserve",by(2))["id"].toInt();avail(2,"2,2,0,0");
 preview(true,A,"2-1");confirm();avail(2,"2,1,1,0");check("B active",call("receipt",by(rb))["active"].toBool());
 login(admin);auto z=rec("2-1",1);check("reservation match",z["reservation"].toInt()==ra&&z["account"]==A);
 auto list=call("desk",by(2))["items"].toList();check("desk B",list.size()==1&&list.first().toMap()["id"].toInt()==rb);
 wait(16500);clean();ret("2-1",A);shelf("2-1");login(B);call("cancel",by(rb));avail(2,"4,0,0,0");
 login(admin);auto h=first("records",{{"account",A},{"code","1-1"},{"query","从零搭建"},{"tab",3}});qInfo()<<h;check("records",h["id"].toInt()==1&&h["renewals"].toInt()==1&&h["reservation"].toInt()==2);
 }
 if(stage=="readers"){
 login(admin);QString a="QA3R01";M m{{"name","三轮样本"},{"account",a},{"type","学生"},{"password","reader123"}};
 call("registerReader",m);call("registerReader",m,false);for(QString field:QStringList{"name","account","password"}){auto bad=m;bad["account"]="QA3bad";bad[field]=field=="account"?QString(33,'x'):"";call("registerReader",bad,false);}
 auto old=reader(a);int rid=old["id"].toInt();check("registration",rid>20&&old["type"]=="学生"&&reader("QA3bad").isEmpty());
 login(a);login(admin);int id=borrow(7,"7-1",a);days(id,30,0);ret("7-1",a);shelf("7-1");
 M edit=old;edit["original"]=old;edit["name"]="三轮编辑";edit["type"]="教职工";call("editReader",edit);
 edit["name"]="过期资料";call("editReader",edit,false);check("edited",reader("三轮编辑")["id"].toInt()==rid&&reader(a)["type"]=="教职工"&&rec("7-1",3)["account"]==a);
 library::LibraryService stale(*db2.data);check("parallel login",stale.loginReader(a,"reader123").data.has_value());int i=borrow(8,"8-1",a);days(i,60,0);
 status(a,"停用");auto reserve=stale.reserveBook(9);auto queue=stale.joinWaitlist(9);auto renew=stale.renewMyLoan(i);qInfo()<<reserve.message<<queue.message<<renew.message;check("old session",!reserve.data&&!queue.data&&!renew.data&&queue.message.contains("停用"));borrow(9,"9-1",a,false);
 r->exitReader(true);auth(a,0,"reader123",false);login(admin);ret("8-1",a);shelf("8-1");status(a,"正常");login(a);login(admin);check("enabled",call("readerInfo",{{"account",a}})["restricted"].toBool()==false);
 }
 if(stage=="late"){
 QString a="202601010";login(admin);int uid=reader(a)["id"].toInt();check("fixture",uid==10);
 auto overdue=[&](int n){auto code=sid(n)+"-1";int i=borrow(n,code,a);check("new loan",i>8);sql("update 借阅信息表 set 借出时间=now()-interval 32 day,应还时间=now()-interval 2 day where 实际归还时间 is null and 读者ID=10 and 借阅ID="+sid(i));return i;};
 auto restricted=[&](){return call("readerInfo",{{"account",a}})["restricted"].toBool();};
 int i=overdue(10);check("staff late",rec("10-1",2)["late"].toBool()&&restricted()&&first("desk",{{"id",10},{"tab",2}})["id"].toInt()==i);
 borrow(11,"11-1",a,false);call("remind",by(i));call("remind",by(i),false);
 login(a);auto row=first("loans",{{"tab",3}});qInfo()<<row;check("late",row["status"]=="逾期"&&row["id"].toInt()==i);call("renew",by(i),false);days(i,30,0);
 auto msg=first("messages");int mid=msg["id"].toInt();check("one reminder",msg["unread"].toBool()&&mid&&call("messages",{})["items"].toList().size()==1);
 call("read",by(mid));check("read",!first("messages")["unread"].toBool());qInfo()<<r->request("read",by(mid));check("read twice",!first("messages")["unread"].toBool());
 login(admin);ret("10-1",a);shelf("10-1");check("late after return",restricted());borrow(11,"11-1",a,false);call("lift",by(uid));check("lift",!restricted());
 int j=overdue(11);check("new restriction",restricted());borrow(12,"12-1",a,false);status(a,"停用");auto due=sql("select 应还时间 from 借阅信息表 where 借阅ID="+sid(j));call("lift",by(uid));call("lift",by(uid),false);
 check("independent",!restricted()&&reader(a)["status"]=="停用"&&loan("11-1")==j&&due==sql("select 应还时间 from 借阅信息表 where 借阅ID="+sid(j)));ret("11-1",a);shelf("11-1");status(a,"正常");
 }
 qInfo()<<"DONE"<<stage;return 0;
}
