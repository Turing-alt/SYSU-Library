pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: desk
    required property var shell
    readonly property var dataPage:shell.dataSet
    readonly property var args:shell.routeArgs
    readonly property string page:shell.route
    readonly property int tab:args.tab||0
    readonly property bool circulation:page==="desk"
    readonly property bool records:page==="records"
    readonly property bool people:page==="readers"
    readonly property bool catalog:page==="catalog"
    readonly property bool copies:page==="copies"
    readonly property bool shelf:page==="shelf"
    readonly property bool notices:page==="announcements"
    readonly property bool suggestions:page==="suggestions"
    readonly property bool picking:catalog && !!args.request
    readonly property var book:dataPage.book||({})
    readonly property var counts:dataPage.counts||[0,0,0]
    readonly property int number:circulation||catalog ? (dataPage.page||args.page||1) : Math.min(args.page||1,pages)
    readonly property int limit:catalog?20:10
    readonly property int pages:Math.max(1,Math.ceil((dataPage.total||0)/limit))
    readonly property var list:circulation||catalog?shell.rows:shell.rows.slice((number-1)*limit,number*limit)
    readonly property real u:shell.u
    readonly property var heading:({
        desk:["借还办理","CIRCULATION DESK","有效申请 / VALID REQUESTS"],
        catalog:picking?["关联书目","LINK PUBLICATION","书目总数 / TITLES"]:["馆藏管理","COLLECTIONS","书目总数 / TITLES"],
        shelf:["待上架","SHELVING","待上架 / PENDING"],
        copies:["实体册管理","BOOK COPIES","实体册 / COPIES"],
        readers:["读者管理","READERS","读者总数 / READERS"],
        records:["记录查询","LOAN RECORDS","记录总数 / RECORDS"],
        announcements:["公告管理","ANNOUNCEMENTS","公告总数 / NOTICES"],
        suggestions:["荐购管理","PURCHASE REQUESTS","荐购总数 / REQUESTS"]
    })[page]||[]
    property alias scrollView:viewport
    readonly property var tabs:circulation?["借书办理 / CHECK OUT","还书办理 / CHECK IN","逾期提醒 / OVERDUE"]:
        suggestions?["全部 / ALL","待处理 / PENDING","已采纳 / ACCEPTED","未采纳 / DECLINED"]:
        records?["全部 / ALL","借阅中 / ON LOAN","已逾期 / OVERDUE","已归还 / RETURNED"]:[]
    readonly property bool books:catalog || !!dataPage.choosing
    readonly property var columns:notices?
        [[.11,"编号 / ID"],[.35,"公告标题 / TITLE"],[.14,"置顶状态 / PIN"],[.19,"发布时间 / PUBLISHED"],[.21,"操作 / ACTIONS"]]:
        suggestions?[[.11,"荐购编号 / ID"],[.26,"书籍 / PUBLICATION"],[.19,"读者与时间 / READER"],[.17,"处理进度 / STATUS"],[.27,"操作 / ACTIONS"]]:
        books?
        [[.14,"书目编号 / ID"],[.34,"书名 / TITLE"],[.21,"作者 / AUTHOR"],[.16,"可借 / STOCK"],[.15,"操作 / ACTION"]]:
        people?[[.18,"学号或工号 / ID"],[.18,"姓名 / NAME"],[.15,"类型 / TYPE"],[.14,"状态 / STATUS"],[.35,"操作 / ACTIONS"]]:
        copies||shelf?[[.21,"实体条码 / BARCODE"],[.24,shelf?"书名 / TITLE":"位置 / LOCATION"],[.17,shelf?"来源 / SOURCE":"状态 / STATUS"],[.22,"更新时间 / UPDATED"],[.16,"操作 / ACTION"]]:
        records?[[.13,"借阅编号 / ID"],[.19,"读者 / READER"],[.23,"图书 / BOOK"],[.19,"应还时间 / DUE"],[.12,"状态 / STATUS"],[.14,"操作 / ACTION"]]:
        !book.id?[[.11,tab?"借阅编号 / LOAN":"申请编号 / REQUEST"],[.20,"书名 / BOOK"],[.14,"读者 / READER"],
            [.15,tab?"实体条码 / CODE":"申请时间 / CREATED"],[.16,tab?"应还时间 / DUE":"取书截止 / UNTIL"],[.12,"状态 / STATUS"],[.12,"操作 / ACTION"]]:
        [[.17,tab?"借阅编号 / LOAN":"申请编号 / REQUEST"],[.145,"读者 / READER"],[.23,tab?"实体条码 / BARCODE":"申请时间 / CREATED"],[.16,tab?"应还时间 / DUE":"取书截止 / UNTIL"],[.14,"状态 / STATUS"],[.155,"操作 / ACTION"]]

    function runSearch(){
        let term=query.text.trim()
        if(circulation && /^RE-[0-9]+$/i.test(term)) {shell.refine({query:term,id:0,code:"",tab:0});return}
        shell.refine({query:term,account:records?readerFilter.text.trim():"",code:records?barcodeFilter.text.trim():"",id:0})
    }
    function setTab(n){
        if(circulation) shell.refine({tab:n,id:book.id||0,code:dataPage.code||""})
        else shell.refine({tab:n})
    }
    function bookForm(edit) {
        const initial=picking?{title:args.request.title,author:args.request.author,isbn:args.request.isbn}:{}
        editor.begin(edit?"editBook":"createBook",edit?"编辑书目":"新增书目",edit?"EDIT PUBLICATION":"NEW PUBLICATION",edit?book:initial,[
            ["title","书名 / TITLE"],["author","作者 / AUTHOR"],["publisher","出版社 / PUBLISHER"],
            ["isbn","国际标准书号 / ISBN"],["category","分类 / CATEGORY"],["english","英文书名 / ENGLISH TITLE"],
            ["year","出版年份 / YEAR"],["pages","页数 / PAGES"],["cover","封面路径 / COVER PATH"],["synopsis","内容简介 / SYNOPSIS","long"]])
    }
    function readerForm(r) {
        let edit=!!r
        let schema=[["account","学号或工号 / ACCOUNT",edit?"fixed":""],["name","姓名 / NAME"],["type","读者类型 / TYPE","type"]]
        if(!edit)schema.push(["password","初始密码 / PASSWORD","secret"])
        editor.begin(edit?"editReader":"registerReader",edit?"编辑读者":"登记读者",edit?"EDIT READER":"NEW READER",
                     edit?Object.assign({},r,{original:r}):{type:"学生"},schema)
    }
    function borrower(r) {
        let info=shell.api.request("readerInfo",{account:r.account})
        if(info.offline){shell.connectionWarning();return}
        if(info.error){shell.showDialog("无法读取读者资料","READER",info.error);return}
        editor.begin("readerInfo","读者资料","READER PROFILE",r,[],info.summary)
        editor.canLift=!!info.restricted
    }
    function borrow(r){
        let values={id:(r&&r.bookId)||book.id,account:r?r.account:"",reservation:r?r.id:0,code:dataPage.code||"",title:(r&&r.title)||book.title}
        let schema=[["title","书名 / TITLE","fixed"]]
        if(r)schema.push(["reservation","申请编号 / REQUEST NO.","fixed"])
        schema.push(["account","学号或工号 / ACCOUNT",r?"fixed":""],["code","实体条码 / BARCODE"])
        editor.begin("previewBorrow",r?"办理借出":"现场借阅",r?"CHECK OUT":"ON-SITE CHECKOUT",values,schema,
                     r?r.name+"   ·   取书截止 "+r.end:"请核对读者身份，并扫描当前书目的实体条码。")
    }
    function loanDetails(r){
        shell.showDialog("借阅记录","LOAN  ·  #"+r.id,"《"+r.title+"》\n"+r.name+"  ·  "+r.account+
            "\n\n实体条码    "+r.code+"\n借出时间    "+r.start+"  ·  "+r.channel+"\n应还时间    "+r.end+
            "\n归还时间    "+(r.returned?r.returned+"  ·  "+r.returnChannel:"尚未归还")+
            "\n续借次数    "+r.renewals+(r.reservation?"\n预约编号    "+r.reservation:""))
    }
    function noticeForm(r){
        let data=Object.assign({},r||{})
        let now=new Date()
        let beijing=new Date(now.getTime()+(now.getTimezoneOffset()+480)*60000)
        data.pinStart=data.pinStart||Qt.formatDateTime(beijing,"yyyy-MM-dd HH:mm")
        data.pinEnd=data.pinEnd||Qt.formatDateTime(new Date(beijing.getTime()+604800000),"yyyy-MM-dd HH:mm")
        editor.pinEnabled=!!r && (r.state==="置顶中" || r.state==="待置顶")
        if(r && r.state==="置顶已结束"){
            data.pinStart=Qt.formatDateTime(beijing,"yyyy-MM-dd HH:mm")
            data.pinEnd=Qt.formatDateTime(new Date(beijing.getTime()+604800000),"yyyy-MM-dd HH:mm")
        }
        editor.begin(r?"editNotice":"publishNotice",r?"编辑公告":"发布公告",r?"EDIT NOTICE":"NEW NOTICE",data,
            [["title","公告标题 / TITLE"],["body","公告正文 / CONTENT","long"],
             ["pin","定时置顶 / PIN ANNOUNCEMENT","toggle"],
             ["pinStart","开始时间 · 北京时间 / yyyy-MM-dd HH:mm","schedule"],
             ["pinEnd","结束时间 · 北京时间 / yyyy-MM-dd HH:mm","schedule"],
             ["department","发布部门 / DEPARTMENT（选填）"],["links","附件链接 / HTTPS（选填，每行一个）","long"]],
            "同一时间最多置顶三条。取消勾选并保存即可取消置顶。")
    }
    function requestSummary(r){
        return "《"+r.title+"》\n作者    "+(r.author||"未提供")+"\nISBN    "+(r.isbn||"未提供")+
            "\n读者    "+r.reader+"  ·  #"+r.readerId+"    "+r.time+"\n\n荐购理由\n"+(r.reason||"未填写")
    }
    function decision(r,accept){
        editor.begin(accept?"acceptSuggestion":"declineSuggestion",accept?"确认采纳":"确认不采纳",
            "PURCHASE REQUEST  /  #"+r.id,r,[],requestSummary(r)+"\n\n提交后不能更改处理结果。")
    }
    function pickBook(r){
        const request=args.request
        const target=shell.api.request("bindingBook",{id:r.id})
        if(target.offline){shell.connectionWarning();return}
        if(target.error){shell.showDialog("无法读取书目","BOOK DETAILS",target.error);return}
        editor.begin("bindSuggestion","确认关联书目","LINK PUBLICATION",{id:request.id,bookId:r.id},[],
            "荐购 #"+request.id+"    《"+request.title+"》\n"+(request.author||"作者未提供")+"  ·  ISBN "+(request.isbn||"未提供")+
            "\n\n馆藏 #"+r.id+"    《"+target.title+"》\n"+target.author+"  ·  "+(target.publisher||"出版社未录入")+
            "\nISBN "+(target.isbn||"未录入")+"\n\n关联后不能改绑。已有在架或借出副本时，系统将立即处理到书通知。")
    }
    function rowAction(r){
        if(notices){
            shell.showDialog("公告详情","NOTICE  /  #"+r.id,r.title+"\n"+r.time+"  ·  "+r.state+(r.pinStart?"\n"+r.pinStart+" — "+r.pinEnd:"")+"\n\n"+r.body)
            return
        }
        if(suggestions){
            shell.showDialog("荐购详情","REQUEST  /  #"+r.id,requestSummary(r)+"\n\n处理结果    "+r.decision+
                (r.bookId?"    ·    书目 #"+r.bookId+(r.notified?"    已通知":"    待通知"):"")+
                "\n馆员回复    "+(r.replied?r.reply:"尚未回复"))
            return
        }
        if(picking){pickBook(r);return}
        if(catalog){shell.go("copies",{id:r.id});return}
        if(dataPage.choosing){shell.refine({id:r.id,code:""});return}
        if(records){loanDetails(r);return}
        if(people){borrower(r);return}
        if(copies||shelf){
            let down=r.status==="在架"
            editor.begin(down?"remove":"shelve",down?"确认下架":"确认上架",down?"REMOVE FROM SHELF":"SHELVE COPY",r,[],
                "《"+(r.title||book.title)+"》\n实体条码    "+r.code+"\n位置    "+r.location)
            return
        }
        if(!tab){borrow(r);return}
        let returning=tab===1
        editor.begin(returning?"checkin":"remind",returning?"确认归还":"发送逾期站内提醒",
            returning?"CHECK IN":"SEND OVERDUE REMINDER",r,[],
            "《"+(r.title||book.title)+"》\n"+r.name+"  ·  "+r.account+"\n实体条码    "+r.code+"\n应还时间    "+r.end+
            (returning?"\n请确认已收到实体书。归还后将转入待上架。":"\n确认向该读者发送站内提醒？"))
    }
    function cells(r){
        if(notices)return ["# "+r.id,r.title,r.state,r.time]
        if(suggestions)return ["# "+r.id,r.title+(r.author?"\n"+r.author:""),r.reader+"\n"+r.time,
            r.decision+" · "+(r.replied?"已回复":"未回复")+
            (r.bookId?"\n#"+r.bookId+(r.notified?" · 已通知":" · 待通知"):r.decision==="已采纳"?"\n待关联":"")]
        if(books)return ["# "+r.id,r.title+"\n"+r.publisher,r.author,r.available+" / "+r.copies+" 册"]
        if(people)return [r.account,r.name,r.type,r.status]
        if(copies||shelf)return [r.code,shelf?r.title:r.location,shelf?r.source:r.status,r.time]
        let name=r.name+"\n"+r.account
        if(records)return ["LO-"+r.id,name,r.title+"\n"+r.code,r.end,r.returned?"已归还":r.late?"已逾期":"借阅中"]
        let values=[(tab?"LO-":"RE-")+r.id,name,tab?r.code:r.start,r.end,tab?(r.late?"已逾期":"借阅中"):"待取书"]
        if(!book.id)values.splice(1,0,r.title)
        return values
    }

    component LabelText:Text {
        property real px:16
        textFormat:Text.PlainText
        font.family:desk.shell.serif
        font.pixelSize:Math.max(12,px*desk.u)
        color:desk.shell.ink
        verticalAlignment:Text.AlignVCenter
        wrapMode:Text.Wrap
    }
    component Hint:LabelText {
        px:12;font.family:desk.shell.sans;color:desk.shell.muted;font.letterSpacing:.5
    }
    component Rule:Rectangle {height:1;width:parent.width;color:desk.shell.line}
    component Link:AbstractButton {
        id:control
        property bool filled:false
        property bool framed:false
        property real px:14
        hoverEnabled:true;opacity:enabled?1:.45
        implicitHeight:framed||filled?Math.max(39,47*desk.u):32
        implicitWidth:implicitContentWidth+(framed||filled?32:6)
        padding:0
        background:Rectangle {
            color:control.filled?desk.shell.ink:control.hovered?desk.shell.line:"transparent"
            border.width:control.framed||control.visualFocus?1:0
            border.color:control.visualFocus?desk.shell.amber:desk.shell.muted
            Rule {anchors.bottom:parent.bottom;visible:!control.framed&&!control.filled;color:desk.shell.muted}
        }
        contentItem:LabelText {
            text:control.text;px:control.px;horizontalAlignment:Text.AlignHCenter
            color:control.filled?desk.shell.paper:desk.shell.ink
            wrapMode:Text.NoWrap;elide:Text.ElideRight
        }
        HoverHandler {cursorShape:Qt.PointingHandCursor}
    }
    component Input:TextField {
        id:field
        implicitHeight:Math.max(39,47*desk.u);padding:10
        color:desk.shell.ink;placeholderTextColor:desk.shell.muted
        selectionColor:desk.shell.ink;selectedTextColor:desk.shell.paper
        font.family:desk.shell.sans;font.pixelSize:Math.max(14,16*desk.u)
        background:Rectangle {color:field.readOnly?desk.shell.panel:desk.shell.paper;border.color:field.activeFocus?desk.shell.ink:desk.shell.muted}
    }
    Flickable {
        id:viewport
        anchors.fill:parent;clip:true;contentHeight:column.height+110
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:ScrollBar {}
        Component.onCompleted:Qt.callLater(function(){
            if(viewport) viewport.contentY=Math.max(0,Math.min(viewport.contentHeight-viewport.height,desk.args.offset||0))
        })
        Column {
            id:column;x:Math.max(30,desk.width*.03);width:desk.width-2*x
            Item {
                width:parent.width;height:Math.max(155,175*desk.u)
                Column {
                    width:parent.width*.31;anchors.verticalCenter:parent.verticalCenter;spacing:8
                    Link {framed:true;text:desk.picking||desk.args.fromSuggestions?"← 返回荐购管理":desk.copies||desk.shelf?"← 返回馆藏  ·  BACK":desk.args.fromReader?"← 返回读者管理":"← 返回工作台  ·  BACK TO DASHBOARD"
                        px:12;implicitHeight:32;onClicked:desk.shell.back()}
                    Hint {text:"STAFF ACCESS";font.family:desk.shell.roman;font.letterSpacing:1.5}
                    Hint {width:parent.width;text:"当前馆员   "+desk.dataPage.staff}
                }
                Column {
                    anchors.centerIn:parent;spacing:10*desk.u
                    LabelText {anchors.horizontalCenter:parent.horizontalCenter;text:desk.heading[0];px:60;font.letterSpacing:3}
                    Hint {anchors.horizontalCenter:parent.horizontalCenter;text:desk.heading[1];font.family:desk.shell.roman;font.letterSpacing:4}
                }
                Column {
                    anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;spacing:10
                    Hint {text:desk.dataPage.choosing?"匹配书目 / BOOKS":desk.heading[2]}
                    LabelText {anchors.right:parent.right;px:42;font.family:desk.shell.roman;text:String(desk.circulation&&!desk.dataPage.choosing?desk.counts[0]:desk.dataPage.total).padStart(2,"0")}
                }
            }
            Rule {}
            RowLayout {
                width:parent.width;spacing:18*desk.u;height:Math.max(94,117*desk.u);visible:!desk.copies
                LabelText {Layout.preferredWidth:Math.min(180*desk.u,parent.width*.16);px:17
                    text:desk.notices?"公告检索 / SEARCH":desk.suggestions?"荐购检索 / SEARCH":desk.people?"读者检索 / READER":desk.records?"筛选 / FILTER":desk.circulation?"借还检索 / SEARCH":"图书检索 / SEARCH"}
                ColumnLayout {
                    Layout.fillWidth:true;Layout.minimumWidth:110;spacing:6
                    Input {id:query;Layout.fillWidth:true;Layout.minimumWidth:100;text:desk.args.query||""
                        placeholderText:desk.circulation?"书名、书目编号、条码、读者姓名、学工号或申请编号":desk.notices?"公告标题、正文或发布人":desk.suggestions?"荐购书名":desk.people?"学号、工号或姓名":desk.records?"书名":desk.shelf?"书名或实体条码":"书名、书目编号或实体条码"
                        onAccepted:desk.runSearch()}
                    Hint {visible:desk.circulation;text:"扫描条码可按书办理，输入 RE-7 等可查申请。重名时可输入「读者:姓名」"}
                }
                Input {id:readerFilter;Layout.preferredWidth:parent.width*.18;visible:desk.records;text:desk.args.account||"";placeholderText:"学号或工号";onAccepted:desk.runSearch()}
                Input {id:barcodeFilter;Layout.preferredWidth:parent.width*.18;visible:desk.records;text:desk.args.code||"";placeholderText:"实体条码";onAccepted:desk.runSearch()}
                Link {text:"查询 / SEARCH";filled:true;Layout.preferredWidth:Math.min(185*desk.u,parent.width*.16);onClicked:desk.runSearch()}
                Link {visible:desk.circulation && (!!desk.args.query||!!desk.book.id||!!query.text)
                    text:"清除筛选 / RESET";onClicked:{query.clear();desk.shell.refine({id:0,code:"",query:""})}}
                Link {visible:desk.notices;framed:true;text:"发布公告 / NEW";onClicked:desk.noticeForm(null)}
                Link {visible:desk.suggestions;framed:true;filled:!!desk.args.unreplied;text:filled?"✓ 仅未回复":"仅未回复"
                    onClicked:desk.shell.refine({unreplied:!desk.args.unreplied,query:query.text.trim()})}
                Link {visible:desk.catalog&&!desk.picking;text:"待上架 / SHELF";onClicked:desk.shell.go("shelf")}
                Link {visible:desk.catalog||desk.people;framed:true;text:desk.people?"登记读者 / NEW":"新增书目 / NEW"
                    onClicked:desk.people?desk.readerForm(null):desk.bookForm(false)}
            }
            Rule {visible:!desk.copies}
            RowLayout {
                visible:!!desk.book.id;width:parent.width;spacing:24*desk.u
                height:Math.max(135*desk.u,implicitHeight+36)
                Column {
                    Layout.preferredWidth:parent.width*.29;spacing:8
                    LabelText {text:desk.book.title||"";px:27;width:parent.width}
                    Hint {text:[desk.book.author,desk.book.publisher].filter(Boolean).join("  ·  ");width:parent.width}
                }
                Rectangle {width:1;Layout.preferredHeight:78*desk.u;color:desk.shell.line}
                Column {
                    Layout.fillWidth:true;spacing:6
                    LabelText {px:15;width:parent.width;text:"书目编号   #"+desk.book.id+"     ·     "+(desk.book.category||"")}
                    LabelText {px:15;width:parent.width;text:"馆藏 "+desk.book.copies+" 册   ·   借出 "+desk.book.borrowed+" 册   ·   暂留 "+desk.book.held+" 册"}
                    Hint {text:"●  可借 "+desk.book.available+" 册"+(desk.dataPage.code?"    当前副本 "+desk.dataPage.code:"")
                        width:parent.width;color:desk.book.available?desk.shell.good:desk.shell.amber}
                    Hint {visible:desk.copies;width:parent.width;text:"ISBN   "+(desk.book.isbn||"未录入")+"     "+(desk.book.year||"")}
                }
                Rectangle {width:1;Layout.preferredHeight:78*desk.u;color:desk.shell.line}
                Column {
                    Layout.preferredWidth:parent.width*.24;spacing:8
                    Link {anchors.horizontalCenter:parent.horizontalCenter;framed:true;enabled:desk.copies||!!desk.dataPage.onsite
                        text:desk.copies?"登记实体册 / ADD COPY":"现场借阅 / CHECK OUT"
                        onClicked:desk.copies?editor.begin("registerCopy","登记实体册","ADD COPY",desk.book,[["title","书名 / TITLE","fixed"],["code","实体条码 / BARCODE"],["location","馆藏位置 / LOCATION"]]):desk.borrow(null)}
                    Hint {visible:desk.circulation;width:parent.width;horizontalAlignment:Text.AlignHCenter
                        text:desk.dataPage.reason||"无需预约，核对读者与实体书后办理"}
                    Link {anchors.horizontalCenter:parent.horizontalCenter;visible:desk.copies;text:"编辑书目 / EDIT";onClicked:desk.bookForm(true)}
                }
            }
            Rule {visible:!!desk.book.id}
            Row {
                visible:desk.tabs.length>0;width:parent.width;spacing:Math.min(55,desk.width*.03)
                Repeater {
                    model:desk.tabs
                    AbstractButton {
                        id:tabButton
                        required property int index
                        required property string modelData
                        height:Math.max(58,73*desk.u);implicitWidth:implicitContentWidth+6
                        hoverEnabled:true
                        contentItem:LabelText {
                            px:16;wrapMode:Text.NoWrap
                            text:tabButton.modelData+(desk.circulation&&!desk.dataPage.choosing?"   ("+String(desk.counts[tabButton.index]).padStart(2,"0")+")":"")
                            color:desk.tab===tabButton.index||tabButton.hovered?desk.shell.ink:desk.shell.muted
                        }
                        background:Item {Rule {anchors.bottom:parent.bottom;height:2;visible:desk.tab===tabButton.index||tabButton.visualFocus;color:desk.shell.ink}}
                        HoverHandler {cursorShape:Qt.PointingHandCursor}
                        onClicked:desk.setTab(index)
                    }
                }
            }
            Rule {visible:desk.tabs.length>0}
            Hint {
                visible:desk.picking;width:parent.width;topPadding:12;bottomPadding:12
                text:desk.picking?"荐购 #"+desk.args.request.id+"    《"+desk.args.request.title+"》    "+
                    (desk.args.request.author||"作者未提供")+"    ·    ISBN "+(desk.args.request.isbn||"未提供")+
                    "\n请选择对应版本。新增书目后，请返回此页完成关联。":""
            }
            Hint {visible:!!desk.dataPage.choosing && desk.list.length>0;text:"共找到 "+desk.dataPage.total+" 本图书，本页 "+desk.list.length+" 本，请选择要办理的书目。";height:48}
            LabelText {
                visible:!desk.list.length;width:parent.width;height:165;horizontalAlignment:Text.AlignHCenter;color:desk.shell.muted
                text:desk.circulation&&!desk.dataPage.choosing?
                    ["当前没有有效申请。","当前没有在借记录。","当前没有逾期记录。"][desk.tab]:"暂无匹配记录。"
            }
            Row {
                visible:desk.list.length>0;width:parent.width;height:63*desk.u
                Repeater {model:desk.columns
                    Hint {required property var modelData;width:parent.width*modelData[0];height:parent.height;text:modelData[1];px:11}
                }
            }
            Rule {visible:desk.list.length>0}
            Repeater {
                model:desk.list
                Column {
                    id:record
                    required property var modelData
                    readonly property var r:modelData
                    readonly property var values:desk.cells(r)
                    width:column.width
                    Row {
                        width:parent.width;height:Math.max(94*desk.u,actions.implicitHeight+32,fields.implicitHeight+36)
                        Row {
                            id:fields;width:parent.width*(1-desk.columns[desk.columns.length-1][0]);anchors.verticalCenter:parent.verticalCenter
                            Repeater {
                                model:record.values
                                LabelText {
                                    required property int index
                                    required property var modelData
                                    width:column.width*desk.columns[index][0];rightPadding:14
                                    text:String(modelData||"—");px:index===1?17:15
                                    color:desk.suggestions&&index===3?(record.r.decision==="待处理"?desk.shell.amber:record.r.decision==="已采纳"?desk.shell.good:desk.shell.muted):
                                        ["已逾期","停用","已下架"].includes(text)?desk.shell.danger:
                                        ["在架","正常","借阅中"].includes(text)?desk.shell.good:
                                        ["待取书","待上架"].includes(text)?desk.shell.amber:desk.shell.ink
                                }
                            }
                        }
                        Flow {
                            id:actions;anchors.verticalCenter:parent.verticalCenter;width:parent.width-fields.width;spacing:12
                            Link {
                                text:desk.notices||desk.suggestions?"详情":desk.picking?"选择书目":desk.catalog?"管理馆藏":desk.dataPage.choosing?"进入办理":desk.records?"查看详情":desk.people?"读者资料":
                                    desk.shelf||desk.copies?(record.r.status==="在架"?"确认下架":"确认上架"):["办理借出","办理归还","发送提醒"][desk.tab]
                                visible:!desk.copies||["在架","待上架","已下架"].includes(record.r.status)
                                onClicked:desk.rowAction(record.r)
                            }
                            Link {visible:desk.notices;text:"编辑 / 置顶";onClicked:desk.noticeForm(record.r)}
                            Link {visible:desk.notices;text:"删除"
                                onClicked:editor.begin("deleteNotice","确认删除公告","DELETE NOTICE  /  #"+record.r.id,record.r,[],
                                    "《"+record.r.title+"》\n"+record.r.publisher+"  ·  "+record.r.time+"\n\n删除后无法恢复，读者将无法再查看这条公告。")}
                            Link {visible:desk.suggestions&&record.r.decision==="待处理";text:"采纳";onClicked:desk.decision(record.r,true)}
                            Link {visible:desk.suggestions&&record.r.decision==="待处理";text:"不采纳";onClicked:desk.decision(record.r,false)}
                            Link {visible:desk.suggestions&&!record.r.replied;text:"回复"
                                onClicked:editor.begin("replySuggestion","回复读者","REPLY  /  #"+record.r.id,record.r,
                                    [["reply","回复内容 / REPLY","long"]],desk.requestSummary(record.r)+"\n\n回复仅可提交一次。")}
                            Link {visible:desk.suggestions&&record.r.decision==="已采纳"&&!record.r.bookId;text:"关联书目"
                                onClicked:desk.shell.go("catalog",{query:record.r.title,request:{id:record.r.id,title:record.r.title,
                                    author:record.r.author,isbn:record.r.isbn}})}
                            Link {visible:desk.suggestions&&!!record.r.bookId;text:"查看馆藏"
                                onClicked:desk.shell.go("copies",{id:record.r.bookId,fromSuggestions:true})}
                            Hint {visible:desk.copies && !["在架","待上架","已下架"].includes(record.r.status);text:"暂不可操作"}
                            Link {visible:desk.people;text:"编辑";onClicked:desk.readerForm(record.r)}
                            Link {visible:desk.people;text:record.r.status==="正常"?"停用":"启用"
                                onClicked:{
                                    let stop=record.r.status==="正常"
                                    editor.begin("changeStatus",stop?"确认停用账号":"确认启用账号","ACCOUNT STATUS",
                                        Object.assign({},record.r,{original:record.r,status:stop?"停用":"正常"}),[],
                                        record.r.name+"  ·  "+record.r.account+(stop?"\n停用后读者将无法正常借阅。":""))
                                }}
                            Link {visible:desk.people;text:"借阅记录";onClicked:desk.shell.go("records",{account:record.r.account,fromReader:true})}
                        }
                    }
                    Rule {}
                }
            }
            RowLayout {
                width:parent.width;height:85
                Hint {Layout.fillWidth:true;text:"SYSU LIBRARY   ·   STAFF CONSOLE";font.family:desk.shell.roman;font.letterSpacing:1.4}
                Link {visible:desk.number>1;text:"← 上一页";onClicked:desk.shell.refine({page:desk.number-1})}
                Hint {visible:desk.pages>1;text:desk.number+"  /  "+desk.pages;horizontalAlignment:Text.AlignHCenter;Layout.preferredWidth:85}
                Link {visible:desk.number<desk.pages;text:"下一页 →";onClicked:desk.shell.refine({page:desk.number+1})}
            }
        }
    }

    Timer {
        running:desk.notices && !editor.visible
        interval:15000;repeat:true
        onTriggered:{
            let result=desk.shell.api.request("announcements",desk.args)
            if(!result.error && !result.offline)desk.shell.dataSet=result
        }
    }
    readonly property bool editing:editor.visible
    Popup {
        id:editor
        parent:Overlay.overlay
        anchors.centerIn:parent
        width:Math.min(desk.width-40,610*desk.u)
        height:Math.min(desk.height-48,form.height+footer.height+padding*2+24)
        padding:30*desk.u
        modal:true
        focus:true
        closePolicy:Popup.CloseOnEscape
        Overlay.modal: Rectangle {color:"#99000000"}
        background:Rectangle {
            color:desk.shell.paper;border.color:desk.shell.muted
            Rectangle {visible:editor.schema.length>0;width:5;height:parent.height;color:desk.shell.ink}
        }
        property string op
        property string heading
        property string english
        property string note
        property string issue
        property bool pinEnabled:false
        property var values:({})
        property var schema:[]
        property bool canLift:false
        property bool pending:false
        function begin(action,title,en,data,fields,message){
            op=action
            heading=title
            english=en
            issue=""
            note=message||""
            canLift=false
            values=Object.assign({},data)
            schema=fields
            scroll.contentY=0
            open()
        }
        onClosed:{schema=[];values={};issue=""}
        function submit(){
            if(pending)return
            if(op==="readerInfo"){
                begin("lift","确认解除禁借","RESTORE BORROWING",values,[],values.name+"  ·  "+values.account+"\n确认解除该读者的逾期禁借限制？\n停用账号不会自动启用，未还图书仍须归还。")
                return
            }
            for(let i=0;i<schema.length;++i){
                let group=fields.itemAt(i)
                values[group.keyName]=group.entered
            }
            if(op==="editNotice"||op==="publishNotice")values.pin=pinEnabled
            pending=true
            let result=desk.shell.api.request(op,values)
            pending=false
            if(result.offline){close();desk.shell.connectionWarning();return}
            if(result.error){issue=result.error;return}
            if(op==="previewBorrow"){
                begin("checkout","确认借出","CONFIRM CHECKOUT",values,[],"《"+values.title+"》\n"+result.summary)
                return
            }
            const next=op==="createBook"?result.id:0
            const linked=op==="bindSuggestion"
            const root=desk.shell
            close()
            if(linked){root.back();root.showDialog("关联成功","LINKED",result.message);return}
            root.staffSaved(result.message,next)
        }
        contentItem:Item {
            Flickable {
                id:scroll
                anchors.fill:parent
                anchors.bottomMargin:footer.height+24
                clip:true
                contentHeight:form.height
                boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:ScrollBar {}
                Column {
                    id:form;width:scroll.width;spacing:19*desk.u
                    Column {
                        width:parent.width;spacing:5
                        LabelText {width:parent.width;text:editor.heading;px:34;font.letterSpacing:2}
                        Hint {width:parent.width;text:editor.english;px:15;font.letterSpacing:1.6}
                    }
                    LabelText {visible:!!text;width:parent.width;text:editor.note;px:18;lineHeight:1.5}
                    Repeater {
                        id:fields
                        model:editor.schema
                        delegate:Column {
                            id:group
                            visible:kind!=="schedule" || editor.pinEnabled
                            Link {
                                visible:group.kind==="toggle"
                                text:editor.pinEnabled?"☑  定时置顶 / PIN":"☐  定时置顶 / PIN"
                                onClicked:editor.pinEnabled=!editor.pinEnabled
                            }
                            required property var modelData
                            readonly property string keyName:modelData[0]
                            readonly property string kind:modelData[2]||""
                            readonly property string initial:String(editor.values[keyName]||"")
                            property string choice:initial
                            readonly property string entered:kind==="type"?choice:kind==="long"?area.text:entry.text
                            width:form.width;spacing:8
                            Hint {visible:group.kind!=="toggle";width:parent.width;px:14;color:desk.shell.ink;text:group.modelData[1]+(group.kind==="fixed"?"     自动填入 · 不可更改":"")}
                            Input {
                                id:entry;width:parent.width
                                visible:group.kind!=="toggle"&&group.kind!=="long"&&group.kind!=="type"
                                text:group.initial
                                readOnly:group.kind==="fixed"
                                echoMode:group.kind==="secret"?TextInput.Password:TextInput.Normal
                                onActiveFocusChanged:if(activeFocus)scroll.contentY=Math.max(0,Math.min(group.y,form.height-scroll.height))
                            }
                            TextArea {
                                id:area;visible:group.kind==="long";width:parent.width
                                text:visible?group.initial:"";wrapMode:TextEdit.Wrap
                                height:Math.max(104,contentHeight+24);padding:10
                                font.family:desk.shell.sans;font.pixelSize:16*desk.u;color:desk.shell.ink
                                background:Rectangle {color:desk.shell.paper;border.color:area.activeFocus?desk.shell.ink:desk.shell.muted}
                            }
                            Row {
                                visible:group.kind==="type";width:parent.width
                                Link {width:parent.width/2;text:"学生";framed:true;filled:group.choice===text;onClicked:group.choice=text}
                                Link {width:parent.width/2;text:"教职工";framed:true;filled:group.choice===text;onClicked:group.choice=text}
                            }
                        }
                    }
                }
            }
            Column {
                id:footer;width:parent.width;anchors.bottom:parent.bottom;spacing:10
                LabelText {width:parent.width;visible:!!text;color:desk.shell.danger;text:editor.issue;px:15}
                Row {
                    width:parent.width
                    Link {
                        width:confirm.visible?parent.width/2:parent.width;framed:true
                        text:editor.op==="readerInfo"?"关闭 / CLOSE":"取消 / CANCEL";onClicked:editor.close()
                    }
                    Link {
                        id:confirm;width:parent.width/2;filled:true;enabled:!editor.pending
                        visible:editor.op!=="readerInfo"||editor.canLift
                        text:({publishNotice:"发布 / PUBLISH",editNotice:"保存 / SAVE",deleteNotice:"删除 / DELETE",
                            replySuggestion:"发送 / SEND",acceptSuggestion:"采纳 / ACCEPT",declineSuggestion:"不采纳 / DECLINE",
                            bindSuggestion:"关联 / LINK",readerInfo:"解除禁借 / RESTORE",previewBorrow:"核对 / REVIEW"})[editor.op]||"确认 / CONFIRM"
                        onClicked:editor.submit()
                    }
                }
            }
        }
    }
}
