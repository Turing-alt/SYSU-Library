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
 if(stage=="loans"){
 login(admin);check("baseline",loan("1-1")==1);days(1,30,0);avail(1,"3,0,1,0");
 borrow(2,"2-1","999999",false);borrow(2,"2-99",A,false);borrow(1,"1-1",B,false);avail(2,"4,0,0,0");
 for(int n=2;n<=5;++n){int i=borrow(n,sid(n)+"-1",A);days(i,30,0);check("counter",sql("select 借出渠道 from 借阅信息表 where 借阅ID="+sid(i))=="柜台现场");}
 borrow(6,"6-1",A,false);avail(6,"4,0,0,0");
 login(A);call("renew",by(1));call("renew",by(1),false);days(1,60,1);
 check("full",sql("select count(*) from 借阅信息表 where 读者ID=1 and 实际归还时间 is null")=="5");
 login(admin);ret("1-1",A,true);avail(1,"3,0,0,1");borrow(1,"1-1",B,false);shelf("1-1");avail(1,"4,0,0,0");
 login(A);call("renew",by(1),false);days(1,60,1);
 login(admin);for(int n=2;n<=5;++n){QString c=sid(n)+"-1";ret(c,A);shelf(c);}
 auto p=call("previewBorrow",{{"id",6},{"code","6-1"},{"account",T}});qInfo()<<p;int t=borrow(6,"6-1",T);days(t,60,0);login(T);call("renew",by(t));days(t,120,1);login(admin);ret("6-1",T);shelf("6-1");
 }
 QString title="QA二轮递补专用书";
 int q=sql("select 书目ID from 图书信息表 where 书名='"+title+"'").toInt();
 auto active=[&](QString ids){QString x=sql("select group_concat(读者ID order by 预约ID) from 预约信息表 where 预约状态='待取书' and 书目ID="+sid(q));check("held ["+x+"]",x==ids);};
 auto waiting=[&](QString ids){QString x=sql("select group_concat(读者ID order by 入队时间,排队ID) from 排队信息表 where 排队状态='排队中' and 书目ID="+sid(q));check("queue ["+x+"]",x==ids);};
 auto join=[&](QString a){login(a);call("queue",by(q));};
 auto held=[&](int reader){return sql("select 预约ID from 预约信息表 where 预约状态='待取书' and 读者ID="+sid(reader)+" and 书目ID="+sid(q)).toInt();};
 auto cancel=[&](QString a,int n){login(a);call("cancel",by(held(n)));};
 auto status=[&](QString value){M old=call("readers",{{"query",B}})["items"].toList().value(0).toMap();check("reader B",old["account"]==B);M x=old;x["original"]=old;x["status"]=value;call("changeStatus",x);};
 auto add=[&](QString c){call("registerCopy",{{"id",q},{"code",c},{"location","QA区"}});};
 QString c="QA2-1";
 if(stage=="queue"){
 check("new",q==0);login(admin);q=call("createBook",{{"title",title},{"author","测试馆员"},{"category","测试"},{"publisher","测试出版社"}})["id"].toInt();qInfo()<<"book"<<q;
 login(A);call("queue",by(q),false);qInfo()<<call("detail",by(q))["action"];
 login(admin);add(c);avail(q,"0,0,0,1");shelf(c);avail(q,"1,0,0,0");login(A);call("queue",by(q),false);qInfo()<<call("detail",by(q))["action"];
 call("reserve",by(q));join(B);call("queue",by(q),false);join(C);waiting("2,3");login(B);
 call("cancelQueue",by(sql("select 排队ID from 排队信息表 where 读者ID=2 and 排队状态='排队中' and 书目ID="+sid(q)).toInt()));join(B);waiting("3,2");
 cancel(A,1);active("3");waiting("2");login(C);call("requests");login(B);call("requests");int h=held(3);
 check("24 hours",sql("select timestampdiff(second,名额分配时间,取书截止时间) from 预约信息表 where 预约ID="+sid(h))=="86400");
 sql("update 预约信息表 set 名额分配时间=now()-interval 25 hour,取书截止时间=now()-interval 1 hour where 预约ID="+sid(h)+" and 书目ID="+sid(q));
 call("requests");call("requests");active("2");waiting("");check("expired",sql("select 预约状态 from 预约信息表 where 预约ID="+sid(h))=="已过期");cancel(B,2);avail(q,"1,0,0,0");
 }
 if(stage=="shelf"){
 check("book exists",q>0);login(admin);avail(q,"1,0,0,0");int i=borrow(q,c,A);join(B);join(C);login(A);call("renew",by(i),false);days(i,30,0);
 login(admin);status("停用");ret(c,A);active("");waiting("2,3");avail(q,"0,0,0,1");borrow(q,c,C,false);shelf(c);active("3");waiting("2");avail(q,"0,1,0,0");int h=held(3);status("正常");login(B);call("requests");login(C);check("receipt",call("receipt",by(h))["active"].toBool());active("3");waiting("2");
 cancel(C,3);active("2");cancel(B,2);avail(q,"1,0,0,0");
 login(admin);borrow(q,c,A);ret(c,A);add("QA2-2");avail(q,"0,0,0,2");join(B);join(C);login(admin);shelf(c);active("2");waiting("3");avail(q,"0,1,0,1");shelf("QA2-2");active("2,3");waiting("");avail(q,"0,2,0,0");login(B);call("requests");call("requests");login(C);call("requests");active("2,3");
 cancel(B,2);cancel(C,3);avail(q,"2,0,0,0");
 }
 qInfo()<<"DONE"<<stage;return 0;
}
