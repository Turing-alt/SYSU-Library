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
 auth("",0,"abc",false);auth(A,0,"wrong",false);auth("999",1,"admin123",false);auth(A,1,"reader123",false);auth("1",0,"admin123",false);
 login("T2026001");login("1");call("reserve",{{"id",1}},false);login(A);call("publishNotice",{},false);
 auto search=[&](QString term,int page=1){return call("results",{{"query",term},{"page",page}})["items"].toList();};
 for(QString t:QStringList{"从零搭建","孟知行","Building C++ Programs","1-1","1"})check(t,search(t).value(0).toMap()["id"].toInt()==1);
 for(QString t:QStringList{"不存在XYZ","%","_","'abc'"})check(t,search(t).isEmpty());
 QSet<int> ids;for(int p:{1,2,3,2,1}){auto l=search("",p);check("page "+QString::number(p),l.size()==(p==3?10:20));for(auto x:l)ids.insert(x.toMap()["id"].toInt());}
 M one{{"id",1}};auto d=call("detail",one);check("catalog",ids.size()==50&&search("1-1").size()==1&&d["isbn"]=="9787000000018"&&d["author"]=="孟知行");
 for(QString op:QStringList{"browse","recommended"}){auto items=call(op)["items"].toList();check(op,!items.isEmpty()&&call("detail",{{"id",items.first().toMap()["id"]}})["id"]==items.first().toMap()["id"]);}
 auto stock=[&](QString expected){auto x=sql("select concat_ws(',',可借出数,被预订数,已借出数,未上架数) from 图书信息表 where 书目ID=1");check("stock "+x,x==expected);};
login("1");stock("0,3,1,0"); library::LibraryService kiosk(*w.database_);auto k=kiosk.previewKioskLoan(B,"1-2");qInfo()<<k.message;check("kiosk",k.data && !k.data->canBorrow && !kiosk.borrowAtKiosk(B,"1-2").data);stock("0,3,1,0");
 check("loans",sql("select count(*) from 借阅信息表")=="1");for(int i:{5,6,7}){login(i==5?"202601003":i==6?"202601004":A);call("cancel",{{"id",i}});}stock("3,0,1,0");qInfo()<<"DONE";return 0;
}
