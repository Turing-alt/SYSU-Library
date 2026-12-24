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
 auto remove=[&](QString code,bool ok=true){call("remove",{{"code",code}},ok);};
 if(stage=="catalog4"){
 login(admin);QString title="QA4馆藏专用",code="QA4-C1";auto m=form(title,"9787000001015");
 for(QString fixture:QStringList{"title","year","pages"}){auto bad=m;bad[fixture]=fixture=="title"?" ":fixture=="year"?"10000":"-1";call("createBook",bad,false);}
 int id=create(m);avail(id,"0,0,0,0");add(id,code);add(id,code,false);avail(id,"0,0,0,1");auto pending=find("shelf",code);qInfo()<<pending;
 check("pending",pending["location"]=="QA4区"&&!pending["time"].toString().isEmpty()&&!pending["source"].toString().isEmpty()&&find("shelf",title)["code"]==code);
 login(A);call("reserve",by(id),false);login(admin);borrow(id,code,A,false);shelf(code);call("shelve",{{"code",code}},false);avail(id,"1,0,0,0");check("cleared",find("shelf",code).isEmpty());
 remove(code);borrow(id,code,A,false);avail(id,"0,0,0,1");shelf(code);avail(id,"1,0,0,0");
 login(A);int rid=call("reserve",by(id))["id"].toInt();login(admin);remove(code,false);avail(id,"0,1,0,0");login(A);call("cancel",by(rid));login(admin);
 int i=borrow(id,code,A);remove(code,false);avail(id,"0,0,1,0");ret(code,A);auto returned=find("shelf",title);qInfo()<<returned;check("sources",returned["source"]!=pending["source"]&&returned["code"]==code&&returned["location"]=="QA4区");shelf(code);
 m["id"]=id;m["author"]="更新作者";m["publisher"]="更新出版社";m["category"]="四轮分类";m["synopsis"]="第四轮简介";call("editBook",m);check("history",find("catalog",code)["id"]==id&&first("records",{{"code",code}})["id"]==i);
 login(A);auto d=call("detail",by(id));for(QString k:QStringList{"author","publisher","category","synopsis"})check(k,d[k]==m[k]);avail(id,"1,0,0,0");
 }
 if(stage=="notice4"){
 login(admin);QString title="QA4公告组0",body="开馆通知，Library!\n"+QString("请携带读者证。\n").repeated(80)+"四轮结尾";M m{{"title",title},{"body",body}};
 call("publishNotice",{{"title"," "},{"body","x"}},false);call("publishNotice",{{"title","x"},{"body"," "}},false);
 call("publishNotice",m);auto n=find("announcements",title);int i=n["id"].toInt();QString pub=n["publisher"].toString();qInfo()<<"notice"<<i<<pub<<n["time"];
 check("search",i&&find("announcements","四轮结尾")["id"]==i&&find("announcements",pub)["id"]==i);
 login(A);auto a=first("notices");qInfo()<<a["meta"];check("published",a["title"]==title&&a["text"]==body&&a["meta"].toString().contains(pub)&&a["meta"].toString().contains(n["time"].toString()));
 r->exitReader(true);auth("2",1,"admin123",true);n["body"]="四轮更新";call("editNotice",n);auto b=find("announcements",title);check("preserved",b["publisher"]==pub&&b["time"]==n["time"]);login(B);check("updated",first("notices")["text"]=="四轮更新");
 login(admin);for(int j=1;j<=10;j++)call("publishNotice",{{"title","QA4公告组"+sid(j)},{"body","四轮分页"}});
 }
 if(stage=="editor4"){
 w.resize(1320,800);w.show();login(admin);view("catalog","{}");
 js("editor.begin('createBook','新增','NEW',{title:'QA4待修正',year:'10001',author:'QA'},[['title','书名'],['author','作者'],['year','出版年']],'')",true);app.processEvents();js("editor.submit()",true);test("editor.visible && editor.issue.length>0 && editor.values.title==='QA4待修正' && editor.values.year==='10001'");js("editor.close()",true);
 view("announcements","{query:'QA4公告组'}");js("rowAction({id:1,title:'长公告',publisher:'测试',time:'今天',body:'长正文内容。'.repeat(400)})",true);app.processEvents();
 check("scroll",js("dialog.visible && dialog.contentItem.contentHeight>dialog.contentItem.height && dialog.contentItem.height>0").toBool());js("dialog.contentItem.contentY=100");check("scroll moved",js("dialog.contentItem.contentY>0").toBool());js("dialog.close()");
 }
 if(stage=="noticeUI4"){
 login(admin);view("announcements","{query:'QA4公告组',page:2}");test("number===2 && list.length===1");js("noticeForm(list[0])",true);app.processEvents();js("editor.close()",true);app.processEvents();test("list[0].body==='四轮更新'");
 js("editor.begin('deleteNotice','删除','DELETE',list[0],[],'确认')",true);js("editor.close()",true);app.processEvents();check("cancel",rows("announcements",query("QA4公告组")).size()==11);
 call("deleteNotice",by(find("announcements","QA4公告组0")["id"].toInt()));js("reload()");app.processEvents();test("number===1 && pages===1 && list.length===10");check("deleted",find("announcements","QA4公告组0").isEmpty());login(A);check("reader deleted",rows("notices").size()==10);
 }
 QString t="QA4到书甲",u="QA4到书乙",v="QA4拒绝样本";auto fixture=form(t,"9787000001022"),g=form(u,"9787000001039");
 auto sug=[&](QString term){return find("suggestions",term);};
 auto reply=[&](int id,QString text,bool ok=true){call("replySuggestion",{{"id",id},{"reply",text}},ok);};
 auto bind=[&](int id,int book,bool ok=true){call("bindSuggestion",{{"id",id},{"bookId",book}},ok);};
 auto count=[&](int id,int n){check("mail "+sid(id)+" count "+sid(n),sql("select count(*) from 个人消息表 where 关联荐购ID="+sid(id))==sid(n));};
 if(stage=="purchase4"){
 login(A);call("purchase",form("QA4同号","9787000000018"),false);auto known=form("从零搭建 C++ 程序","");known["author"]="孟知行";call("purchase",known,false);call("purchase",form("",""),false);
 call("purchase",fixture);call("purchase",g);call("purchase",form(v,""));login(admin);auto a=sug(t);qInfo()<<a;int i=a["id"].toInt(),j=sug(u)["id"].toInt(),k=sug(v)["id"].toInt();
 check("pending",a["decision"]=="待处理"&&!a["replied"].toBool()&&a["author"]==fixture["author"]&&a["reason"]==fixture["reason"]&&a["reader"]=="林子墨");
 reply(i,"已收到");check("independent",sug(t)["decision"]=="待处理"&&rows("suggestions",{{"query",t},{"unreplied",true}}).isEmpty());
 call("acceptSuggestion",by(i));call("acceptSuggestion",by(j));reply(j,"列入采购");reply(j,"重复",false);call("declineSuggestion",by(j),false);
 call("declineSuggestion",by(k));reply(k,"暂不采购");bind(k,1,false);
 login(A);auto list=rows("purchases");for(auto z:list){auto m=z.toMap();if(m["title"]==t)check("reply",m["text"].toString().contains("已收到"));if(m["title"]==v)check("declined",m["meta"].toString().contains("未采纳")&&m["text"].toString().contains("暂不采购"));}
 login(admin);auto wrong=call("bindingBook",by(1));check("version",wrong["isbn"]!=fixture["isbn"]&&!wrong["publisher"].toString().isEmpty());bind(i,1,false);count(i,0);check("unbound",!sug(t)["bookId"].toInt());
 int x=create(fixture);add(x,"QA4-A");bind(i,x);count(i,0);shelf("QA4-A");count(i,1);check("notified",sug(t)["notified"].toBool());
 int y=create(g);add(y,"QA4-B");shelf("QA4-B");count(j,0);bind(j,y);count(j,1);bind(j,x,false);bind(j,y,false);remove("QA4-B");shelf("QA4-B");count(j,1);check("binding",sug(u)["bookId"]==y);
 login(A);int unread=call("profile",{})["unread"].toInt();auto msg=first("messages");qInfo()<<msg;check("recipient",msg["text"].toString().contains(u)&&msg["unread"].toBool());int mid=msg["id"].toInt();call("read",by(mid));login(B);for(auto z:rows("messages"))check("private",z.toMap()["id"]!=mid&&!z.toMap()["text"].toString().contains("QA4到书"));
 login(A);check("read",call("profile",{})["unread"].toInt()==unread-1&&!first("messages")["unread"].toBool());
 }
 if(stage=="filter4"){
 login(C);for(int i=0;i<12;i++)call("purchase",form("QA4筛选组"+sid(i),""));login(admin);call("acceptSuggestion",by(sug("QA4筛选组11")["id"].toInt()));
 }
 if(stage=="filterUI4"){
 login(admin);view("suggestions","{query:'QA4筛选组',tab:1,unreplied:true,page:2}");test("number===2 && list.length===1 && dataPage.total===11");
 js("go('catalog',{})");js("back()");app.processEvents();test("args.query==='QA4筛选组' && args.unreplied && tab===1 && number===2");
 reply(js("list[0].id",true).toInt(),"已登记");js("reload()");app.processEvents();test("number===1 && list.length===10 && dataPage.total===10");
 }
 qInfo()<<"DONE"<<stage;return 0;
}
