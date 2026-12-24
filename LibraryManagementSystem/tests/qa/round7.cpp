#include <QQuickItem>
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
 auto rows=[&](QString op,M args=M{}){return call(op,args)["items"].toList();};
 auto first=[&](QString op,M args=M{}){return rows(op,args).value(0).toMap();};
 auto query=[](QString s){return M{{"query",s}};};
 auto find=[&](QString op,QString term){return first(op,query(term));};
 auto add=[&](int id,QString code,bool ok=true){call("registerCopy",{{"id",id},{"code",code},{"location","QA4区"}},ok);};
 auto form=[](QString title,QString isbn){return M{{"title",title},{"author","四轮作者"},{"publisher","四轮出版社"},{"category","测试"},{"isbn",isbn},{"year",2026},{"pages",200},{"reason","四轮核对"}};};
 auto create=[&](M m){int id=call("createBook",m)["id"].toInt();qInfo()<<"book"<<id;return id;};
 auto js=[&](QString exp,bool desk=false){QObject* root=r->findChild<QQuickWidget*>()->rootObject();if(desk){auto screen=qmlContext(root)->objectForName("screen");check("loader",screen!=nullptr);root=screen->property("item").value<QObject*>();check("page",root!=nullptr);}
 QQmlContext ctx(qmlContext(root)); if(desk){for(auto o:root->findChildren<QObject*>())if(o->property("schema").isValid()&&o->property("op").isValid())ctx.setContextProperty("editor",o);} QQmlExpression e(&ctx,root,exp);auto v=e.evaluate();if(e.hasError()){qWarning()<<e.error();exit(6);}qInfo()<<exp.left(48)<<v;return v;};
 auto view=[&](QString page,QString args){js("go('"+page+"',"+args+")");app.processEvents();};
 auto test=[&](QString x){check(x,js(x,true).toBool());};
login(A);QList<int> ids;
for(int n=1;n<=11;n++)ids<<call("reserve",by(n))["id"].toInt();
login(admin);
view("desk","{}");test("list.length===10 && counts[0]===11 && cells(list[0]).length===6 && !!list[0].title");
test("list[0].account==='202601001'");check("second",rows("desk",{{"page",2}}).size()==1);
check("reader",rows("desk",query(A)).size()==10);
check("name",rows("desk",query(first("desk")["name"].toString())).size()==10);
check("request",find("desk","RE-"+sid(ids.first()))["bookId"].toInt()==1);
check("barcode",call("desk",query("1-1"))["code"]=="1-1");
call("checkout",{{"id",1},{"reservation",ids.first()},{"code","1-1"},{"account",A}});
check("loan",first("desk",{{"tab",1}})["code"]=="1-1");
check("late",rows("desk",{{"tab",2}}).isEmpty());
ret("1-1",A);shelf("1-1");login(A);for(int i:ids.mid(1))call("cancel",by(i));
login(admin);check("clean",rows("desk").isEmpty());return 0;}
