pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: app
    required property var api
    property bool day: api.light()
    readonly property color paper: day ? "#ffffff":"#030405"
    readonly property color panel: day ? "#fafafa":"#0a0a0a"
    readonly property color ink: day ? "#181919":"#e9e7e4"
    readonly property color muted: day ? "#585858":"#aaa9a9"
    readonly property color line: day ? "#c5c5c5":"#38393a"
    readonly property color good: day ? "#007452":"#27c692"
    readonly property color danger: day ? "#b62922":"#ff796d"
    readonly property color amber: day ? "#865900":"#e6bd55"
    readonly property real u: Math.max(.77,Math.min(1.35,width/1688,height/927))
    readonly property real margin: width*.036
    readonly property string serif: Qt.fontFamilies().indexOf("Noto Serif SC")>=0?"Noto Serif SC":"SimSun"
    readonly property string sans: "Microsoft YaHei"
    readonly property string roman: "Georgia"
    property string route: ""
    property bool staff:false
    property var routeArgs: ({})
    property var dataSet: ({})
    property var history: []
    property var rows: dataSet.items || []
    property string errorText: ""
    property bool busy: false
    property string dust: (route==="home" || route==="search" || route==="results") && !dialog.visible && !errorText ? route:""
    onDustChanged: api.particles(dust,day)
    onDayChanged: if(api) api.particles(dust,day)
    color: paper

    function enter(page,book) {
        if(page==="login") staff=book===1
        history=[]
        dialog.close()
        load(page,{id:book})
    }
    function load(page,args) {
        screen.active=false
        routeArgs=args
        route=page
        dataSet=page==="login" || page==="search" ? {}:api.request(page,args)
        errorText=dataSet.error || ""
        screen.active=true
        if(screen.item) screen.item.forceActiveFocus()
        fade.restart()
    }
    function go(page,args) {
        const s=Object.assign({},routeArgs)
        if(screen.item && screen.item.scrollView) s.offset=screen.item.scrollView.contentY
        history=history.concat([{page:route,args:s}])
        load(page,args||{})
    }
    function back() {
        if(route==="login") {api.exitReader(false);return}
        if(history.length===0){if(route!=="home") enter("home",0);return}
        let last=history[history.length-1]
        history=history.slice(0,-1)
        load(last.page,last.args)
    }
    function reload() {load(route,routeArgs)}
    function staffSaved(message,bookId) {
        if(bookId) go("copies",{id:bookId})
        else reload()
        showDialog("操作成功","COMPLETED",message)
    }
    function refine(args) {load(route,Object.assign({},routeArgs,{offset:0,page:1},args))}
    function searchFor(term) {
        if(route==="results") refine({query:term})
        else {
            if(route==="home") go("search",{query:term})
            routeArgs.query=term
            go("results",{query:term,page:1})
        }
    }
    function detail(id){go("detail",{id:id})}
    function reconnect() {
        dialog.close()
        screen.active=false
        history=[]
        routeArgs={}
        dataSet={}
        route=""
        errorText=""
        api.reconnect()
    }
    function connectionWarning() {
        showDialog("数据库连接已断开","CONNECTION LOST",
            "重新连接会退出当前账号。请登录后先核对上次操作的结果，避免重复提交。",
            "重新连接 / RECONNECT",function(){app.reconnect()})
    }
    function showDialog(title,en,body,button,fn,form) {
        dialog.heading=title
        dialog.caption=en
        dialog.body=body
        dialog.action=button||"知道了  /  OK"
        dialog.callback=fn||null
        dialog.form=!!form
        dialog.issue=""
        if(form) {
            bookName.text=form.title||""
            author.text=form.author||""
            isbn.text=form.isbn||""
            reason.text=""
        }
        dialog.open()
    }
    function perform(op,args) {
        if(busy) return
        busy=true
        let result=api.request(op,args)
        busy=false
        if(result.offline){connectionWarning();return}
        if(result.error){
            if(dialog.visible && dialog.form) {dialog.issue=result.error;return}
            reload()
            showDialog("操作未完成","REQUEST FAILED",result.error)
            return
        }
        dialog.close()
        if(op==="reserve"){go("receipt",{id:result.id});return}
        if(op==="purchase"){go("purchases");return}
        reload()
        if(op!=="favorite") showDialog("操作成功","COMPLETED",result.message ||
              (op==="queue"?"已加入排队，可在「我的预约与排队」查看顺位。":"记录已更新。"))
    }
    function purchase(info) {
        showDialog("图书荐购","RECOMMEND A BOOK","","提交荐购  /  SUBMIT",function(){
            perform("purchase",{title:bookName.text,author:author.text,isbn:isbn.text,reason:reason.text})
        },info||{})
    }
    function cancelRecord(item) {
        showDialog(item.queue?"确认退出排队":"确认取消申请",item.queue?"LEAVE WAITLIST":"CONFIRM REQUEST CANCELLATION",
            "《"+item.title+"》\n"+(item.queue?"退出后将失去当前排队顺位。":"取消后将释放暂留名额。")+
            "\n\n记录编号      "+item.id+"\n当前状态      "+item.status,"确认取消  /  CONFIRM",
            function(){perform(item.queue?"cancelQueue":"cancel",{id:item.id})})
    }

    Shortcut {sequence:"Escape"; enabled:!dialog.visible && app.visible && !(screen.item && screen.item.editing); onActivated: app.back()}

    component Txt: Text {
        property real size: 16
        property real tracking: 0
        color:app.ink
        font.family:app.serif
        font.pixelSize:Math.max(12,Math.round(size*app.u))
        font.letterSpacing:tracking*app.u
        textFormat:Text.PlainText
        verticalAlignment:Text.AlignVCenter
        elide:Text.ElideRight
    }
    component Meta: Txt {size:13; color:app.muted; font.family:app.roman;tracking:1.6}
    component Body: Txt {size:14;font.family:app.sans;color:app.muted;wrapMode:Text.Wrap;elide:Text.ElideNone;lineHeight:1.35}
    component Line: Rectangle {height:1;color:app.line}
    component Click: AbstractButton {
        id: link
        property real size:15
        property bool underline:true
        property color tint:app.ink
        property string family:app.serif
        implicitWidth:caption.implicitWidth+4
        implicitHeight:Math.max(29,caption.implicitHeight+10)
        padding:0
        hoverEnabled:true
        contentItem: Txt {
            id:caption
            text:link.text;size:link.size; font.family:link.family
            color:link.hovered?app.amber:link.tint
            horizontalAlignment:Text.AlignHCenter
        }
        background: Rectangle {
            color:"transparent";border.width:link.visualFocus?1:0;border.color:app.amber
            Line {width:parent.width;anchors.bottom:parent.bottom;color:link.hovered?app.amber:link.tint;visible:link.underline}
        }
        opacity:enabled?1:.48
        HoverHandler {cursorShape:Qt.PointingHandCursor}
    }
    component DeskButton: AbstractButton {
        id: act
        property bool primary:false
        implicitHeight:Math.max(44,56*app.u)
        implicitWidth:Math.max(144,implicitContentWidth+34)
        padding:0
        hoverEnabled:true
        opacity:enabled?1:.45
        background: Rectangle {
            clip:true;color:app.paper
            border.width:1;border.color:act.visualFocus?app.amber:app.muted
            Rectangle {
                height:parent.height;width:act.primary||act.hovered?parent.width:0;color:app.ink
                Behavior on width {NumberAnimation {duration:240;easing.type:Easing.OutCubic}}
            }
        }
        contentItem: Txt {
            text:act.text;size:14;tracking:1.5;font.family:app.sans
            horizontalAlignment:Text.AlignHCenter
            color:act.primary||act.hovered?app.paper:app.ink
            Behavior on color {ColorAnimation {duration:140}}
        }
        HoverHandler {cursorShape:Qt.PointingHandCursor}
    }
    component Field: TextField {
        id: field
        color:app.ink;placeholderTextColor:app.muted
        font.family:app.sans;font.pixelSize:Math.max(14,16*app.u)
        implicitHeight:46;leftPadding:12;rightPadding:12
        selectionColor:app.ink;selectedTextColor:app.paper
        background: Rectangle {color:app.paper;border.color:field.activeFocus?app.ink:app.line}
    }
    component SearchBox: Item {
        id: bar
        property alias value:term.text
        property alias hint:term.placeholderText
        height:Math.max(42,51*app.u)
        TextField {
            id:term;width:parent.width-46;height:parent.height
            background:null;padding:0;leftPadding:0
            color:app.ink;placeholderTextColor:app.muted
            font.family:app.serif;font.pixelSize:Math.max(16,21*app.u);font.letterSpacing:1.8
            placeholderText:"搜索图书、作者、编号…"
            onAccepted:app.searchFor(text)
            Component.onCompleted:if(app.route!=="home") Qt.callLater(function(){if(term) term.forceActiveFocus()})
        }
        Click {width:44;height:parent.height;anchors.right:parent.right;text:"→";size:29;underline:false
            Accessible.name:"检索图书";onClicked:app.searchFor(term.text)}
        Line {width:parent.width;anchors.bottom:parent.bottom;color:term.activeFocus?app.ink:app.muted}
    }
    component Sheet: Flickable {
        id: sheet
        property alias scrollView:sheet
        default property alias elements: stack.data
        property real inset:app.margin
        clip:true
        contentWidth:width
        contentHeight:stack.height+95
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {policy:ScrollBar.AsNeeded}
        Column {id:stack;x:sheet.inset;width:sheet.width-2*x}
        Component.onCompleted:Qt.callLater(function(){
            if(sheet) sheet.contentY=Math.max(0,Math.min(sheet.contentHeight-sheet.height,app.routeArgs.offset||0))
        })
    }
    component Space: Item {property real amount:24;height:amount*app.u;width:1}
    component ReturnLink: Click {
        text:"←  返回总览";tint:app.muted;size:14
        onClicked:app.back()
    }
    component Empty: Body {width:parent.width;height:150;text:"暂无记录。";horizontalAlignment:Text.AlignHCenter}
    component Pager: Row {
        property int limit:10
        property int current:app.routeArgs.page||1
        height:visible?52:0;spacing:20;visible:current>1 || app.dataSet.total>limit
        Click {text:"← 上一页";enabled:parent.current>1;onClicked:app.refine({page:parent.current-1})}
        Meta {height:31;text:parent.current+" / "+Math.ceil((app.dataSet.total||0)/parent.limit)}
        Click {text:"下一页 →";enabled:parent.current*parent.limit<app.dataSet.total;onClicked:app.refine({page:parent.current+1})}
    }
    component Header: Item {
        id: head
        property string title
        property string english
        property string section:"LIBRARY COLLECTIONS"
        property string backLabel:"返回总览"
        property string info:"SYSU LIBRARY"
        property string count:String(app.dataSet.total||0).padStart(2,"0")
        width:parent.width;height:Math.max(182,236*app.u)
        ReturnLink {y:height*1.7;text:"← "+head.backLabel+(head.backLabel==="返回总览"?"  ·  BACK TO OVERVIEW":"  ·  BACK");family:app.sans;size:13}
        Column {
            y:parent.height*.53;spacing:7;width:parent.width*.28
            Meta {text:"ARCHIVE ACCESS";size:12}
            Meta {width:parent.width;text:head.info;color:app.ink;tracking:.7;size:13}
            Meta {width:parent.width;text:app.dataSet.name?"USER: "+app.dataSet.name:"中山大学图书馆数字系统";size:13}
        }
        Column {
            anchors.centerIn:parent;spacing:11*app.u
            Meta {anchors.horizontalCenter:parent.horizontalCenter;text:head.section;tracking:3.5;size:12}
            Txt {anchors.horizontalCenter:parent.horizontalCenter;text:head.title;size:63;tracking:3}
            Meta {anchors.horizontalCenter:parent.horizontalCenter;text:head.english;tracking:3.5;size:12}
        }
        Column {
            anchors.right:parent.right;y:parent.height*.47;spacing:16
            Meta {text:"TOTAL RECORDS  /  记录总数";size:12;tracking:.8}
            Txt {anchors.right:parent.right;text:head.count;size:35;font.family:app.roman}
        }
        Line {anchors.bottom:parent.bottom;width:parent.width}
    }
    component Tabs: Item {
        id: tabs
        property var names:[]
        property int chosen:app.routeArgs.tab||0
        signal select(int n)
        width:parent.width;height:Math.max(58,77*app.u)
        Flickable {
            anchors.fill:parent;clip:true;contentWidth:options.width;contentHeight:height
            boundsBehavior:Flickable.StopAtBounds
            Row {
                id:options;spacing:Math.max(14,Math.min(46,(app.width-740)*.05));anchors.verticalCenter:parent.verticalCenter
                Repeater {
                    model:tabs.names
                    Click {
                        required property int index
                        required property string modelData
                        text:modelData+(tabs.chosen===index?"    →":"")
                        family:app.sans;size:14;underline:false
                        tint:tabs.chosen===index?app.ink:app.muted
                        onClicked:tabs.select(index)
                    }
                }
            }
        }
        Line {width:parent.width;anchors.bottom:parent.bottom}
    }

    Loader {
        id:screen;anchors.fill:parent;active:false;focus:true
        sourceComponent:app.errorText?failure:app.staff && app.route!=="home" && app.route!=="login"?staffPage:({
            login:loginPage,home:homePage,search:searchPage,results:resultsPage,detail:detailPage,
            loans:loansPage,receipt:receiptPage,requests:requestsPage,browse:shelfPage,
            recommended:shelfPage,profile:profilePage,favorites:favoritePage,notices:noticeList,article:articlePage,
            messages:newsPage,purchases:newsPage,allFavorites:allFavoritesPage
        })[app.route]||failure
    }
    NumberAnimation {id:fade;target:screen;property:"opacity";from:0;to:1;duration:240}
    Component {id:staffPage;Staff {shell:app}}
    Component {
        id:failure
        Column {
            topPadding:app.height*.28;leftPadding:app.width*.24;spacing:30
            Txt {text:"暂时无法读取";size:34}
            Body {width:app.width*.55;text:app.errorText;color:app.danger}
            Row {spacing:24
                Click {text:app.dataSet.offline?"重新连接":"重新加载"
                    onClicked:app.dataSet.offline?app.reconnect():app.reload()}
                ReturnLink {text:"返回";visible:app.route!=="home"}
                Click {text:"退出登录";onClicked:app.api.exitReader(true)}
            }
        }
    }
    Click {
        id:theme
        width:Math.max(44,52*app.u);height:width
        anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:15
        Accessible.name:app.day?"切换至暗色模式":"切换至亮色模式"
        background:Rectangle {
            color:app.panel;radius:width/2;border.color:theme.hovered||theme.visualFocus?app.amber:app.ink
            Canvas {
                anchors.centerIn:parent;width:30;height:30
                property color pen:app.ink
                onPenChanged:requestPaint()
                onPaint:{
                    let c=getContext("2d")
                    c.reset();c.strokeStyle=pen;c.lineWidth=1.5
                    c.beginPath();c.arc(15,15,app.day?10:5,0,Math.PI*2);c.stroke()
                    if(app.day){c.fillStyle=pen;c.fill();c.fillStyle=app.panel;c.beginPath();c.arc(19,12,8,0,Math.PI*2);c.fill()}
                    else for(let j=0;j<8;j++){let a=j*Math.PI/4;c.beginPath();c.moveTo(15+8*Math.cos(a),15+8*Math.sin(a));c.lineTo(15+12*Math.cos(a),15+12*Math.sin(a));c.stroke()}
                }
            }
        }
        onClicked:{app.api.toggleTheme();app.day=app.api.light()}
    }
    Popup {
        id:dialog
        property string heading
        property string caption
        property string body
        property string action
        property string issue
        property bool form:false
        property var callback:null
        anchors.centerIn:Overlay.overlay;parent:Overlay.overlay
        width:Math.min(dialog.form?590:532,app.width*.68);height:Math.min(app.height-48,fields.implicitHeight+66)
        modal:true;focus:true;padding:32
        closePolicy:Popup.CloseOnEscape
        Overlay.modal:Rectangle {color:"#99000000"}
        background:Rectangle {
            color:app.paper;border.color:dialog.issue||dialog.caption==="REQUEST FAILED"?app.danger:app.muted
            Rectangle {width:5;height:parent.height;color:app.ink;visible:dialog.form}
        }
        contentItem:Flickable {
            contentHeight:fields.implicitHeight;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {}
            Column {
                id:fields;width:parent.width;spacing:13
                Txt {text:dialog.heading;size:35;tracking:2;width:parent.width;wrapMode:Text.Wrap}
                Meta {text:dialog.caption;width:parent.width;size:15}
                Space {amount:10}
                Txt {visible:!dialog.form;width:parent.width;text:dialog.body.split("\n\n")[0];size:19;wrapMode:Text.Wrap;elide:Text.ElideNone;lineHeight:1.2}
                Line {visible:!dialog.form && dialog.body.includes("\n\n");width:parent.width}
                Body {visible:!dialog.form && dialog.body.includes("\n\n");width:parent.width;text:dialog.body.split("\n\n").slice(1).join("\n\n");size:15}
                Column {
                    width:parent.width;visible:dialog.form;spacing:8
                    Meta {text:"书名  /  BOOK TITLE"}
                    Field {id:bookName;width:parent.width}
                    Meta {text:"作者  /  AUTHOR"}
                    Field {id:author;width:parent.width}
                    Meta {text:"国际标准书号  /  ISBN"}
                    Field {id:isbn;width:parent.width}
                    Meta {text:"荐购理由  /  REASON"}
                    TextArea {
                        id:reason;width:parent.width;implicitHeight:Math.max(88,contentHeight+24)
                        color:app.ink;font.family:app.sans;font.pixelSize:15;wrapMode:TextEdit.Wrap;padding:10
                        background:Rectangle {color:app.paper;border.color:reason.activeFocus?app.ink:app.line}
                    }
                }
                Body {text:dialog.issue;visible:!!text;color:app.danger;width:parent.width}
                Space {amount:12}
                Row {
                    width:parent.width
                    DeskButton {width:parent.width/2;visible:!!dialog.callback;text:"取消  /  CANCEL";onClicked:dialog.close()}
                    DeskButton {width:dialog.callback?parent.width/2:parent.width;primary:true;text:dialog.action
                        enabled:!app.busy
                        onClicked:{if(dialog.callback)dialog.callback();else dialog.close()}}
                }
            }
        }
        onOpened:contentItem.contentY=0
    }

    Component {
        id:loginPage
        Item {
            ReturnLink {x:app.margin;y:app.margin;text:"← 返回身份选择"}
            Column {
                width:Math.min(464,app.width*.46);anchors.centerIn:parent;spacing:16
                Meta {text:"SYSU LIBRARY";tracking:4}
                Txt {text:app.staff?"管理员登录":"读者登录";size:44;tracking:4}
                Meta {text:app.staff?"STAFF SIGN IN":"READER SIGN IN"}
                Space {amount:10}
                Meta {text:app.staff?"管理员编号  /  STAFF ID":"学号或工号  /  ACCOUNT"}
                Field {id:account;width:parent.width;onAccepted:password.forceActiveFocus();Component.onCompleted:forceActiveFocus()}
                Meta {text:"密码  /  PASSWORD"}
                Field {
                    id:password;width:parent.width;rightPadding:48
                    echoMode:eye.checked?TextInput.Normal:TextInput.Password
                    onAccepted:submit.submitLogin()
                    onTextChanged:if(!text.length) eye.checked=false
                    AbstractButton {
                        id:eye;anchors.right:parent.right;width:46;height:parent.height
                        checkable:true;hoverEnabled:true
                        Accessible.name:checked?"隐藏密码":"显示密码"
                        ToolTip.visible:hovered;ToolTip.text:Accessible.name
                        onClicked:password.forceActiveFocus()
                        contentItem:Canvas {
                            property color ink:eye.hovered?app.ink:app.muted
                            property bool revealed:eye.checked
                            onInkChanged:requestPaint()
                            onRevealedChanged:requestPaint()
                            onPaint:{
                                let c=getContext("2d")
                                c.reset();c.translate(width/2,height/2)
                                c.strokeStyle=ink;c.lineWidth=1.6
                                c.beginPath();c.moveTo(-11,0);c.quadraticCurveTo(0,-14,11,0)
                                c.quadraticCurveTo(0,14,-11,0);c.stroke()
                                c.beginPath();c.arc(0,0,3,0,Math.PI*2);c.stroke()
                                if(!revealed){c.beginPath();c.moveTo(-9,-9);c.lineTo(9,9);c.stroke()}
                            }
                        }
                    }
                }
                Body {id:loginError;width:parent.width;color:app.danger}
                DeskButton {
                    id:submit;width:parent.width;text:"登 录    ·    SIGN IN"
                    function submitLogin(){
                        if(!account.text.trim()||!password.text){loginError.text="请输入账号和密码。";return}
                        const secret=password.text
                        password.clear()
                        let error=app.api.authenticate(account.text,secret)
                        if(error && app.api.connectionLost()) app.connectionWarning()
                        else if(error) loginError.text=error
                    }
                    onClicked:submitLogin()
                }
            }
        }
    }
    component DustFallback: Canvas {
        id:art
        visible:!app.api.particleReady
        property color shade:app.ink
        onShadeChanged:requestPaint()
        onWidthChanged:requestPaint()
        onHeightChanged:requestPaint()
        onPaint:{
            let c=getContext("2d")
            c.reset();c.fillStyle=shade
            let seed=193
            function u(){seed=seed*16807%2147483647;return seed/2147483647}
            function dot(x,y,alpha){c.globalAlpha=alpha;c.fillRect(x,y,1,1)}
            if(app.route==="home"){
                const s=Math.min(width,height*1.84)
                for(let i=0;i<53000;i++){
                    let a=u()*6.2832,z=2*u()-1,r=Math.sqrt(1-z*z)*(i<26000? .087:.123)*s
                    dot(width*.727+r*Math.cos(a),i<26000?height*.296+r*Math.sin(a):height*.656-Math.abs(r*Math.sin(a)),u()*.39)
                }
                for(let i=0;i<34000;i++){
                    let a=u()*6.2832,d=i<6000?0:u()
                    dot(width*.727+Math.cos(a)*s*.24+u()*3,height*(.656+Math.sin(a)*.025+d*.29)+u()*2,(d===0? .44:.16)*(1-d))
                }
            }else{
                for(let k=0;k<30;k++){
                    let x=app.route==="results"? .25:k<15? .08+.24*u():.68+.25*u()
                    for(let j=0;j<470;j++){
                        let y=u(),delta=(u()+u()+u()-1.5)*(app.route==="results"? .08:.004)
                        dot(width*(x+delta+.008*Math.sin(y*7)),height*y,u()*.28)
                    }
                }
            }
        }
    }
    Component {
        id:homePage
        Item {
            id:home
            readonly property var pick:app.dataSet.pick||({})
            readonly property real railW:Math.max(204,width*.179)
            DustFallback {anchors.fill:parent}
            Rectangle {
                id:rail
                x:parent.width*.027;width:home.railW;height:parent.height
                color:app.panel;border.color:app.line
                readonly property real pad:width*.12
                Txt {x:rail.pad;y:parent.height*.044;width:parent.width-x-4;text:"SYSU LIBRARY";font.family:app.roman
                    size:20;font.bold:true;tracking:3.7;fontSizeMode:Text.HorizontalFit;minimumPixelSize:12}
                Txt {x:rail.pad;y:parent.height*.084;width:parent.width-x-4;text:"中山大学图书馆数字系统";size:14;tracking:2.7
                    fontSizeMode:Text.HorizontalFit;minimumPixelSize:11}
                Line {x:rail.pad;y:parent.height*.138;width:28}
                Column {
                    y:parent.height*.184;width:parent.width
                    Repeater {
                        model:app.staff?["工作台","借还办理","馆藏管理","读者管理","记录查询","公告管理","荐购管理"]:["总览","图书检索","分类浏览","我的借阅","推荐阅读","公告与资讯","个人中心"]
                        AbstractButton {
                            id:nav
                            required property int index
                            required property string modelData
                            width:rail.width;height:rail.height*.096;hoverEnabled:true
                            Accessible.name:modelData
                            background:Item {
                                Rectangle {width:5;height:parent.height;color:app.ink;visible:!nav.index||nav.hovered||nav.visualFocus}
                                Line {x:rail.pad;width:parent.width-x*2;anchors.bottom:parent.bottom;visible:!nav.index||nav.hovered}
                            }
                            contentItem:Item {
                                readonly property color tone:nav.hovered||nav.visualFocus||!nav.index?app.ink:app.muted
                                Txt {x:rail.pad;y:parent.height*.27;text:"0"+(nav.index+1);size:19;font.bold:true;font.family:app.roman;color:parent.tone}
                                Txt {x:rail.width*.28;y:parent.height*.26;text:nav.modelData+(!app.staff && nav.index===5 && app.dataSet.noticeDot?"  •":"");size:18;tracking:3;color:parent.tone}
                                Txt {x:rail.width*.28;y:parent.height*.60;text:(app.staff?["Dashboard","Circulation","Collections","Readers","Records","Notices","Requests"]:["Overview","Search","Browse","My Loans","Recommended","Notices","Profile"])[nav.index]
                                    size:14;font.bold:true;tracking:1.4;color:parent.tone;font.family:app.roman}
                            }
                            HoverHandler {cursorShape:Qt.PointingHandCursor}
                            onClicked:if(index) app.go((app.staff?["home","desk","catalog","readers","records","announcements","suggestions"]:["home","search","browse","loans","recommended","notices","profile"])[index])
                        }
                    }
                }
                Line {x:rail.pad;y:parent.height*.885;width:parent.width-x*2}
                property date now:new Date()
                Timer {interval:10000;running:true;repeat:true;onTriggered:rail.now=new Date()}
                Txt {x:rail.pad;y:parent.height*.91;text:Qt.formatTime(rail.now,"HH:mm");size:22;font.family:app.roman;font.bold:true}
                Meta {x:rail.pad;y:parent.height*.952;text:Qt.formatDate(rail.now,"yyyy.MM.dd")+"  "+["SUN","MON","TUE","WED","THU","FRI","SAT"][rail.now.getDay()];size:12;tracking:1}
                Click {x:parent.width-width-rail.pad;y:parent.height*.90;width:30;text:"−";size:22;underline:false
                    Accessible.name:"退出登录";onClicked:app.signOut()}
            }
            Item {
                visible:app.staff
                x:rail.x+rail.width+app.width*.039;width:app.width*.592-x;height:parent.height
                Line {y:parent.height*.058;width:36;color:app.muted}
                Txt {width:parent.width;y:parent.height*.092;text:"让每一次借还，都有清晰的记录。";size:32;tracking:2
                    fontSizeMode:Text.HorizontalFit;minimumPixelSize:15}
                Meta {y:parent.height*.154;text:"LIBRARY STAFF WORKSPACE.";size:16;tracking:2;font.bold:true}
                Line {width:parent.width;y:parent.height*.234}
                Txt {y:parent.height*.28;text:"借还办理";size:20;tracking:2}
                Click {anchors.right:parent.right;y:parent.height*.28;text:"进入办理";onClicked:app.go("desk")}
                Body {width:parent.width;y:parent.height*.352;text:"检索图书或扫描副本，办理借出、归还与逾期提醒。"}
                Row {
                    y:parent.height*.436;spacing:26*app.u
                    Repeater {
                        model:["借书办理","还书办理","逾期提醒"]
                        Click {required property int index;required property string modelData
                            text:modelData;onClicked:app.go("desk",{tab:index})}
                    }
                }
                Line {width:parent.width;y:parent.height*.548}
                Txt {y:parent.height*.593;text:"当前身份";size:20;tracking:2}
                Body {width:parent.width;y:parent.height*.695;text:"馆员   ·   "+(app.dataSet.staff||"");size:16;color:app.ink}
                Click {y:parent.height*.816;text:"退出登录    /    SIGN OUT";onClicked:app.signOut()}
            }
            Item {
                visible:!app.staff
                x:rail.x+rail.width+app.width*.039;width:app.width*.592-x;height:parent.height
                Line {y:parent.height*.058;width:36;color:app.muted}
                Txt {width:parent.width;y:parent.height*.092;text:"在知识的坐标中，与下一本书相遇。";size:32;tracking:2
                    fontSizeMode:Text.HorizontalFit;minimumPixelSize:15}
                Meta {y:parent.height*.154;text:"MEET THE WORLD ANEW.";size:16;tracking:2.2;font.bold:true}
                Txt {y:parent.height*.238;text:"图书检索";size:19;tracking:2}
                SearchBox {width:parent.width;y:parent.height*.332-height;hint:"搜索书名、作者或编号"}
                Line {width:parent.width;y:parent.height*.389}
                Txt {y:parent.height*.433;text:"我的借阅";size:19;tracking:1.5}
                Click {anchors.right:parent.right;y:parent.height*.445-height/2;text:"查看借阅";onClicked:app.go("loans")}
                Row {
                    y:parent.height*.491-height/2;spacing:9
                    Txt {height:31;text:"已借 "+app.dataSet.borrowed+"/"+app.dataSet.limit+" 册  ·  逾期 "+app.dataSet.overdue+"  ·";size:16}
                    Click {text:"待取书 "+app.dataSet.pending;size:16;underline:hovered;onClicked:app.go("requests")}
                }
                Line {width:parent.width;y:parent.height*.546}
                Txt {y:parent.height*.619-height/2;text:"馆员精选";size:19;tracking:1.5}
                Meta {y:parent.height*.619-height/2;anchors.right:parent.right;anchors.rightMargin:parent.width*.17;text:"STAFF PICKS";font.bold:true;color:app.ink;size:14}
                Txt {y:parent.height*.683;width:parent.width;height:parent.height*.066;text:home.pick.title||app.dataSet.warning||"暂无推荐图书"
                    size:34;tracking:1;fontSizeMode:Text.HorizontalFit;minimumPixelSize:17}
                Txt {y:parent.height*.752;width:parent.width;text:home.pick.id?[home.pick.author,home.pick.publisher,"#"+home.pick.id].join("  ·  "):"";size:15}
                Txt {y:parent.height*.808;width:parent.width;height:parent.height*.055;text:home.pick.synopsis||"";size:16;wrapMode:Text.Wrap;maximumLineCount:2}
                Txt {y:parent.height*.911;text:"在馆 "+home.pick.stock+" 册";color:app.day?"#006968":"#88dfdf";visible:!!home.pick.id}
                Click {y:parent.height*.921-height/2;anchors.right:parent.right;text:"查看馆藏";visible:!!home.pick.id;onClicked:app.detail(home.pick.id)}
            }
        }
    }
    function signOut(){
        showDialog("确认退出登录","SIGN OUT","退出后将返回登录页。","退出  /  SIGN OUT",function(){dialog.close();app.api.exitReader(true)})
    }
    Component {
        id:searchPage
        Item {
            DustFallback {anchors.fill:parent}
            ReturnLink {x:app.width*.032;y:app.height*.045}
            Repeater {
                model:["人类的精神生活史","时间的秩序","算法与文明","知识与世界","计算机科学导论","文化与社会"]
                Txt {
                    required property int index
                    required property string modelData
                    x:app.width*[.168,.188,.277,.728,.866,.848][index]-width/2
                    y:app.height*[.12,.57,.31,.25,.14,.48][index]
                    color:app.muted;opacity:index===2||index===3? .65:1
                    text:modelData.split("").join("\n");size:index===2||index===3?16:19;lineHeightMode:Text.FixedHeight;lineHeight:Math.round(font.pixelSize*1.18)
                }
            }
            SearchBox {width:Math.max(366,parent.width*.315);anchors.centerIn:parent;value:app.routeArgs.query||""}
        }
    }
    component BookRow: AbstractButton {
        id:row
        required property var record
        width:parent.width;height:Math.max(147,174*app.u);hoverEnabled:true
        Accessible.name:record.title
        background:Rectangle {
            color:row.hovered||row.visualFocus?app.panel:"transparent"
            Line {width:parent.width;anchors.bottom:parent.bottom;color:app.muted;opacity:.6}
        }
        contentItem:Item {
            Rectangle {
                id:cover;height:parent.height*.8;width:height*.78;anchors.verticalCenter:parent.verticalCenter
                property real shade:.46+(row.record.id%7)*.05
                color:Qt.rgba(shade,shade,shade,1);radius:2
                Image {anchors.fill:parent;source:row.record.cover||"";asynchronous:true;fillMode:Image.PreserveAspectFit;sourceSize.height:420}
            }
            Column {
                x:cover.width+parent.width*.029;width:statusBox.x-x-15;anchors.verticalCenter:parent.verticalCenter;spacing:5*app.u
                Txt {text:row.record.title;width:parent.width;size:20;font.family:app.sans;font.bold:true;maximumLineCount:2;wrapMode:Text.Wrap}
                Repeater {
                    model:[["作者",row.record.author],["出版社",row.record.publisher],["书目编号",row.record.id],
                           row.record.savedAt?["收藏于",row.record.savedAt]:["出版年",row.record.year]]
                    Row {
                        required property var modelData
                        width:parent.width
                        Txt {width:68*app.u;text:parent.modelData[0];size:14;color:app.muted;font.family:app.sans}
                        Txt {width:parent.width-68*app.u;text:parent.modelData[1]||"未录入";size:14;color:app.muted;font.family:app.sans}
                    }
                }
            }
            Item {
                id:statusBox;width:Math.max(94,parent.width*.132);height:parent.height*.42
                anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
                Rectangle {height:parent.height;width:1;color:app.muted}
                Column {anchors.centerIn:parent;spacing:8
                    Body {text:"馆藏状态";size:12;anchors.horizontalCenter:parent.horizontalCenter}
                    Txt {text:row.record.stock?"可借阅":"暂无可借";font.family:app.sans;color:row.record.stock?app.good:app.muted;size:16;anchors.horizontalCenter:parent.horizontalCenter}
                }
            }
        }
        HoverHandler {cursorShape:Qt.PointingHandCursor}
        onClicked:app.detail(record.id)
    }
    Component {
        id:resultsPage
        Item {
            property alias scrollView:list
            DustFallback {anchors.fill:parent}
            ReturnLink {x:app.width*.032;y:app.height*.045;text:"← 返回检索"}
            SearchBox {id:query;x:parent.width*.392;y:parent.height*.103-height;width:parent.width*.572;value:app.routeArgs.query||""}
            Item {
                id:countBar;x:query.x;y:parent.height*.153;width:query.width;height:50*app.u
                Body {text:"共找到 "+app.dataSet.total+" 条结果  ·  当前展示 "+app.rows.length+" 条馆藏";anchors.verticalCenter:parent.verticalCenter;size:14}
                Pager {limit:20;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;height:32}
            }
            ListView {
                id:list;x:query.x;y:countBar.y+countBar.height;width:query.width;height:parent.height-y-28
                clip:true;boundsBehavior:Flickable.StopAtBounds;model:app.rows
                ScrollBar.vertical:ScrollBar {}
                delegate:BookRow {required property var modelData;record:modelData;width:list.width-16}
                footer:Empty {width:list.width;visible:!app.rows.length;text:"未找到相关馆藏，请更换关键词。";height:visible?120:0}
                Component.onCompleted:Qt.callLater(function(){if(list)list.contentY=app.routeArgs.offset||0})
            }
        }
    }

    Component {
        id:detailPage
        Sheet {
            id:detail
            inset:app.width*.074
            readonly property var b:app.dataSet
            function act(){
                let a=b.action
                if(a==="receipt"){app.go("receipt",{id:b.receipt});return}
                if(a==="purchase"){app.purchase(b);return}
                const hold=a==="reserve"
                app.showDialog(hold?"确认借阅申请":"确认加入排队",hold?"CONFIRM BORROW REQUEST":"JOIN WAITLIST",
                    "《"+b.title+"》\n"+(hold?"申请后将暂留一册，保留 2 小时。请在截止前到馆办理借出。":"当前没有可借名额，取得名额后将转为待取书预约。"),
                    hold?"确认申请  /  CONFIRM":"加入排队  /  JOIN",function(){app.perform(a,{id:b.id})})
            }
            Item {
                width:parent.width;height:Math.max(80,app.height*.10)
                Rectangle {x:-app.width*.026;width:1;height:detail.contentHeight;color:app.line}
                Meta {x:-app.width*.046;y:55;rotation:90;transformOrigin:Item.TopLeft;text:"COLLECTIONS · ARCHIVE";tracking:4}
                ReturnLink {
                    x:24;y:16
                    property string prev:app.history.length?app.history[app.history.length-1].page:"home"
                    text:prev==="messages"?"←  返回个人消息  ·  MESSAGES":prev==="results"?"←  返回检索  ·  BACK TO SEARCH":prev==="home"?"←  返回总览  ·  OVERVIEW":"←  返回  ·  BACK"
                    underline:false;family:app.sans
                }
                Column {
                    anchors.right:bookmark.left;anchors.rightMargin:24;y:18;spacing:6
                    Meta {text:"ACCESS CODE";size:12}
                    Txt {text:"SYS-LIB-"+detail.b.id;anchors.right:parent.right;size:14;font.family:app.roman}
                }
                Click {id:bookmark;anchors.right:parent.right;y:15;width:48;height:45;underline:false
                    Accessible.name:detail.b.favorite?"取消收藏":"收藏图书"
                    contentItem:Canvas {
                        property color pen:app.ink
                        onPenChanged:requestPaint()
                        onPaint:{
                            const c=getContext("2d");c.reset();c.strokeStyle=pen;c.fillStyle=pen;c.lineWidth=1.4
                            c.beginPath();c.moveTo(16,10);c.lineTo(31,10);c.lineTo(31,31);c.lineTo(23,26);c.lineTo(16,31);c.closePath()
                            if(detail.b.favorite)c.fill()
                            c.stroke()
                        }
                    }
                    onClicked:{
                        if(detail.b.favorite===undefined)app.showDialog("收藏状态读取失败","FAVORITES",detail.b.favoriteError||"请稍后重试。")
                        else app.perform("favorite",{id:detail.b.id,value:!detail.b.favorite})
                    }
                }
            }
            Item {
                width:parent.width;height:Math.max(info.height,coverBlock.height+coverBlock.y)
                Column {
                    id:coverBlock
                    x:parent.width*.076;width:parent.width*.20;y:app.height*.07;spacing:17
                    Rectangle {
                        width:parent.width;height:width*1.34;border.color:app.line
                        gradient:Gradient {
                            GradientStop {position:0;color:app.panel}
                            GradientStop {position:.5;color:app.day?"#eee":"#101113"}
                            GradientStop {position:1;color:app.panel}
                        }
                        Grid {
                            anchors.fill:parent;anchors.margins:20;columns:7;rows:9
                            Repeater {model:63
                                Item {width:parent.width/7;height:parent.height/9
                                    Rectangle {anchors.centerIn:parent;width:2;height:1;color:app.line}
                                }
                            }
                        }
                        Meta {x:18;y:17;text:"# "+detail.b.id}
                        Column {width:parent.width*.86;anchors.centerIn:parent;spacing:20
                            Txt {width:parent.width;size:25;text:detail.b.title;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter;maximumLineCount:5;lineHeight:1.28}
                            Meta {width:parent.width;text:"LIBRARY COLLECTION";horizontalAlignment:Text.AlignHCenter;size:11;tracking:.9}
                        }
                    }
                    Space {amount:17}
                    Meta {anchors.horizontalCenter:parent.horizontalCenter;text:"CURRENT STATUS / 馆藏状态";tracking:.6;size:12}
                    Body {anchors.horizontalCenter:parent.horizontalCenter;text:"●   在馆 "+detail.b.stock+" 册  ·  "+(detail.b.stock?"可借阅":"暂无可借");color:detail.b.stock?app.good:app.muted}
                }
                Column {
                    id:info
                    x:parent.width*.365;width:parent.width-x
                    Meta {text:"THE WORK  /  馆藏书籍"}
                    Space {amount:21}
                    Txt {text:detail.b.title;width:parent.width;size:39;wrapMode:Text.Wrap;elide:Text.ElideNone}
                    Space {amount:28}
                    Body {text:[detail.b.author,detail.b.publisher].filter(Boolean).join("     │     ");width:parent.width;color:app.ink;size:17}
                    Space {amount:44}
                    Line {width:parent.width}
                    Space {amount:33}
                    Grid {
                        width:parent.width;columns:2;rowSpacing:30*app.u
                        Repeater {
                            model:[["PUBLISHER / 出版社",detail.b.publisher],["BOOK ID / 书目编号",detail.b.id],
                                ["ISBN / 国际标准书号",detail.b.isbn],["YEAR & PAGES / 出版年份与页数",detail.b.year+(detail.b.pages?"  /  "+detail.b.pages+" 页":"")]]
                            Column {
                                required property var modelData
                                width:parent.width/2;spacing:16*app.u
                                Meta {text:parent.modelData[0];size:12;width:parent.width;tracking:1}
                                Txt {width:parent.width-15;text:parent.modelData[1]||"馆藏记录未录入";wrapMode:Text.Wrap;size:16}
                            }
                        }
                    }
                    Space {amount:46}
                    Line {width:parent.width}
                    Space {amount:37}
                    Meta {text:"SYNOPSIS / 内容简介"}
                    Space {amount:30}
                    Body {width:parent.width;text:detail.b.synopsis||"馆藏记录尚未录入内容简介。";size:15}
                    Space {amount:42}
                    Row {
                        width:parent.width;spacing:24*app.u
                        DeskButton {
                            width:(parent.width-parent.spacing)/2;height:68*app.u
                            text:({reserve:"申请借阅  ·  BORROW",receipt:"查看回执  ·  RECEIPT",queue:"加入排队  ·  WAITLIST",purchase:"图书荐购  ·  REQUEST"})[detail.b.action]||"暂不可申请"
                            enabled:!!detail.b.action;onClicked:detail.act()
                        }
                        DeskButton {width:(parent.width-parent.spacing)/2;height:68*app.u;text:"我的预约  ·  RESERVATIONS";onClicked:app.go("requests")}
                    }
                    Body {width:parent.width;text:detail.b.reason||"";visible:!!text;topPadding:12}
                }
            }
            Space {amount:59}
            Line {width:parent.width}
            Space {amount:50}
            Meta {text:"SIMILAR READINGS";size:14;tracking:3}
            Space {amount:24}
            Item {
                width:parent.width;height:63*app.u
                Txt {text:"相关推荐阅读";size:38;tracking:3}
                Click {text:"VIEW ALL  全部推荐";anchors.right:parent.right;onClicked:app.go("recommended")}
            }
            Empty {visible:!app.rows.length;text:app.dataSet.warning||"暂无相关推荐"}
            Row {
                width:parent.width
                Repeater {
                    model:app.rows
                    Column {
                        required property var modelData
                        width:parent.width/4;spacing:10
                        Line {width:parent.width-18}
                        Click {width:parent.width-18;text:parent.modelData.title;size:18;underline:false;onClicked:app.detail(parent.modelData.id)}
                        Body {width:parent.width-18;text:parent.modelData.author;horizontalAlignment:Text.AlignHCenter}
                    }
                }
            }
        }
    }
    Component {
        id:loansPage
        Sheet {
            id:loans
            readonly property var sizes:width<=1150?[.13,.34,.17,.17,.19]:[.13,.40,.16,.14,.17]
            Header {title:"我的借阅";english:"MY BORROWINGS";section:"PERSONAL ARCHIVES";info:"SYSTEM NODE: SYSU LIBRARY"}
            Item {
                width:parent.width;height:filters.height
                Tabs {id:filters;width:parent.width-130;names:["全部 / ALL","待取书 / READY","借阅中 / ON LOAN","已逾期 / OVERDUE","已归还 / RETURNED"]
                    onSelect:n=>app.refine({tab:n})}
                Click {text:"预约与排队 →";anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;size:14;onClicked:app.go("requests")}
                Line {width:parent.width;anchors.bottom:parent.bottom}
            }
            Space {amount:24}
            Row {
                width:parent.width;height:46*app.u
                Repeater {
                    model:["编号 / LOAN NO.","书籍详情 / PUBLICATION","关键时间 / TIMELINE","状态 / STATUS","地点与操作 / NOTICE"]
                    Meta {required property int index;required property string modelData
                        width:parent.width*loans.sizes[index];height:parent.height;size:12;tracking:.5;text:modelData}
                }
            }
            Line {width:parent.width}
            Empty {visible:app.rows.length===0;text:"当前筛选条件下没有借阅记录。"}
            Repeater {
                model:app.rows
                Item {
                    id:entry
                    required property var modelData
                    readonly property var r:modelData
                    readonly property bool late:r.status==="逾期"
                    readonly property color tone:late?app.danger:r.pending?app.amber:r.returned?app.muted:app.good
                    width:parent.width;height:Math.max(175*app.u,columns.height+69*app.u)
                    Row {
                        id:columns;y:36*app.u;width:parent.width
                        Meta {width:parent.width*loans.sizes[0];text:(entry.r.pending?"RE-":"LO-")+String(entry.r.id).padStart(6,"0");color:app.ink;tracking:.5}
                        Column {
                            width:parent.width*loans.sizes[1];spacing:8
                            Txt {
                                width:parent.width-26;size:25;text:entry.r.title;wrapMode:Text.Wrap;elide:Text.ElideNone
                                color:bookHover.hovered?app.amber:app.ink
                                HoverHandler {id:bookHover;cursorShape:Qt.PointingHandCursor}
                                TapHandler {onTapped:app.detail(entry.r.book)}
                            }
                            Meta {width:parent.width-28;text:entry.r.byline||"";tracking:0;size:13;color:app.ink;wrapMode:Text.Wrap;elide:Text.ElideNone}
                        }
                        Column {
                            width:parent.width*loans.sizes[2];spacing:11*app.u
                            Meta {text:entry.r.pending?"取书截止 / UNTIL":entry.r.returned?"归还时间 / RETURNED":"应还日期 / DUE";tracking:.4;size:12}
                            Txt {text:entry.r.time.slice(0,10);font.family:app.sans;size:15}
                            Body {size:12;color:entry.late?app.danger:app.muted
                                text:entry.r.pending?entry.r.time.slice(-5)+" 截止":entry.r.returned?entry.r.time.slice(-5):
                                    entry.late?(entry.r.days<0?"逾期 "+(-entry.r.days)+" 天":"已逾期"):entry.r.days>0?"剩余 "+entry.r.days+" 天":"今日到期"}
                        }
                        Item {
                            width:parent.width*loans.sizes[3];height:30
                            Rectangle {
                                height:Math.max(25,28*app.u);width:Math.min(parent.width-5,tag.implicitWidth+18)
                                color:"transparent";border.color:entry.tone
                                Txt {
                                    id:tag;anchors.centerIn:parent;size:12;color:entry.tone;font.family:app.sans
                                    text:"●  "+(entry.late?"已逾期 / OVERDUE":entry.r.pending?"待取书 / READY":entry.r.returned?"已归还 / RETURNED":"借阅中 / ON LOAN")
                                }
                            }
                        }
                        Column {
                            width:parent.width*loans.sizes[4];spacing:9*app.u
                            Meta {text:entry.r.pending?"取书提示 / PICKUP":entry.late?"归还提示 / NOTICE":"快捷操作 / ACTION";tracking:.3;size:12}
                            Click {
                                visible:entry.r.pending||entry.r.returned||(!entry.late&&!entry.r.renewals)
                                text:entry.r.pending?"查看回执 / RECEIPT":entry.r.returned?"查看馆藏 / VIEW":"申请续借 / RENEW"
                                size:13;family:app.sans
                                onClicked:{
                                    if(entry.r.pending)app.go("receipt",{id:entry.r.id})
                                    else if(entry.r.returned)app.detail(entry.r.book)
                                    else app.showDialog("确认续借","CONFIRM RENEWAL","《"+entry.r.title+"》\n当前应还时间    "+entry.r.time+
                                        "\n每笔借阅最多续借一次。","确认续借 / RENEW",function(){app.perform("renew",{id:entry.r.id})})
                                }
                            }
                            Body {width:parent.width;size:13;color:app.ink;visible:!!text
                                text:entry.late?"请尽快归还实体书。":entry.r.renewals&&!entry.r.returned?"已办理续借。":""}
                            Body {width:parent.width;size:12
                                text:entry.r.pending?"请在截止前到馆办理借出。":entry.r.returned?"实体条码  "+entry.r.barcode:"请携带实体书到馆归还。"}
                        }
                    }
                    Line {width:parent.width;anchors.bottom:parent.bottom}
                }
            }
            Space {}
            Pager {}
        }
    }
    component ReceiptField: Column {
        property string label
        property string value
        property string note
        width:(parent.width-90*app.u)/2;spacing:10*app.u
        Meta {width:parent.width;text:parent.label;size:12;tracking:1.4}
        Txt {width:parent.width;text:parent.value;size:27;font.family:app.sans;tracking:1;wrapMode:Text.Wrap;elide:Text.ElideNone}
        Meta {width:parent.width;text:parent.note;size:12;tracking:.6;wrapMode:Text.Wrap;elide:Text.ElideNone}
    }
    Component {
        id:receiptPage
        Sheet {
            id:slip
            readonly property var r:app.dataSet
            property real now:Date.now()
            readonly property int seconds:Math.max(0,Math.ceil(((r.deadline||0)-now)/1000))
            readonly property bool active:!!r.active && seconds>0
            readonly property string status:active?"待取书":r.status==="待取书"?"已过期":r.status
            Timer {interval:1000;running:slip.active;repeat:true;onTriggered:slip.now=Date.now()}
            inset:app.width*.088
            Item {
                width:parent.width;height:48*app.u
                Rectangle {x:-app.width*.04;width:1;height:Math.max(app.height,slip.contentHeight);color:app.line}
                Meta {x:-app.width*.061;y:50;rotation:90;transformOrigin:Item.TopLeft;text:"COLLECTIONS · ARCHIVE";tracking:4}
                ReturnLink {y:12;text:"← 返回  ·  BACK";underline:false;family:app.sans;size:13}
                Column {
                    y:9;anchors.right:parent.right;spacing:4
                    Meta {text:"RESERVATION ID";size:12}
                    Txt {anchors.right:parent.right;text:"#RE-"+String(slip.r.id).padStart(6,"0");font.family:app.roman}
                }
            }
            Meta {anchors.horizontalCenter:parent.horizontalCenter;text:slip.active?"RESERVATION CONFIRMED  /  借阅预约成功":"RESERVATION RECORD  /  "+slip.status;color:slip.active?app.good:app.muted;size:12;tracking:2}
            Space {amount:21}
            Txt {anchors.horizontalCenter:parent.horizontalCenter;text:slip.active?"确认借阅受理":"借阅申请回执";size:63;tracking:6}
            Space {amount:18}
            Meta {anchors.horizontalCenter:parent.horizontalCenter;text:slip.active?"RESERVATION CONFIRMED.  PLEASE COLLECT BEFORE THE DEADLINE.":"SYSU LIBRARY  ·  RESERVATION ARCHIVE";size:14}
            Space {amount:app.height<780?33:78}
            Rectangle {
                width:Math.min(parent.width,940*app.u);height:board.height+126*app.u
                anchors.horizontalCenter:parent.horizontalCenter;color:app.panel;border.color:app.line
                Column {
                    id:board;width:parent.width-104*app.u;anchors.centerIn:parent;spacing:49*app.u
                    Row {
                        width:parent.width;spacing:90*app.u
                        ReceiptField {label:"书名 / BOOK TITLE";value:slip.r.title;note:slip.r.reader}
                        ReceiptField {label:"取书方式 / PICKUP";value:"自助机或馆员柜台";note:"到馆核销后才计入在借册数"}
                    }
                    Line {width:parent.width}
                    Row {
                        width:parent.width;spacing:90*app.u
                        ReceiptField {label:"书目编号 / BOOK ID";value:"# "+slip.r.book;note:"分配时间  "+slip.r.allocated}
                        ReceiptField {
                            label:slip.active?"剩余保留时长 / HOLD TIME REMAINING":"预约状态 / STATUS"
                            value:slip.active?[Math.floor(slip.seconds/3600),Math.floor(slip.seconds/60)%60,slip.seconds%60].map(v=>String(v).padStart(2,"0")).join(":"):slip.status
                            note:"取书截止  "+slip.r.expires
                        }
                    }
                }
            }
            Space {amount:50}
            Row {
                anchors.horizontalCenter:parent.horizontalCenter;spacing:32*app.u
                DeskButton {visible:slip.active;width:272*app.u;text:"取消借阅  ·  CANCEL REQUEST";onClicked:app.cancelRecord(slip.r)}
                DeskButton {width:272*app.u;text:"我的借阅  ·  MY LOANS";onClicked:{app.history=[{page:"home",args:{}}];app.load("loans",{})}}
            }
            Space {amount:48}
            Line {width:parent.width}
            Meta {topPadding:12;text:"SYSU LIBRARY ARCHIVE SYSTEM     |     CONFIRMATION PAGE";size:12}
        }
    }
    Component {
        id:requestsPage
        Sheet {
            Header {title:"预约与排队";english:"MY RESERVATIONS";section:"PERSONAL ARCHIVES";backLabel:"返回"}
            Empty {visible:!app.rows.length;text:"暂无预约或排队记录。"}
            Repeater {
                model:app.rows
                Column {
                    id:req
                    required property var modelData
                    property var r:modelData
                    width:parent.width;spacing:16
                    Space {amount:10}
                    Meta {text:(req.r.queue?"WAITLIST  /  排队  #":"REQUEST  /  预约  #")+req.r.id+"      ·      "+req.r.allocated}
                    RowLayout {
                        width:parent.width;spacing:26
                        Txt {Layout.fillWidth:true;text:req.r.title;size:24;wrapMode:Text.Wrap}
                        Body {text:req.r.status+(req.r.position?"  ·  第 "+req.r.position+" 位":"");color:req.r.active?app.amber:app.muted}
                        Click {text:req.r.queue?"查看馆藏":"查看回执";onClicked:req.r.queue?app.detail(req.r.book):app.go("receipt",{id:req.r.id})}
                        Click {visible:req.r.active;text:req.r.queue?"退出排队":"取消申请";onClicked:app.cancelRecord(req.r)}
                    }
                    Body {visible:!!req.r.expires;text:"取书截止   "+req.r.expires}
                    Line {width:parent.width}
                }
            }
        }
    }

    Component {
        id:allFavoritesPage
        Sheet {
            id:collection
            readonly property string category:app.routeArgs.category||""
            readonly property bool byTitle:!!app.routeArgs.byTitle
            function filter(changes) {
                app.refine(Object.assign({query:keyword.text.trim()},changes))
            }
            Header {
                title:"全部收藏";english:"ALL FAVORITES";section:"PERSONAL ARCHIVE"
                backLabel:"返回虚拟书架"
            }
            Space {}
            RowLayout {
                width:parent.width;spacing:20*app.u
                Field {
                    id:keyword;Layout.fillWidth:true;text:app.routeArgs.query||""
                    placeholderText:"搜索收藏中的书名、作者或书目编号"
                    onAccepted:collection.filter({})
                }
                Click {text:"搜索 →";onClicked:collection.filter({})}
                Click {text:"重置";tint:app.muted;onClicked:app.refine({query:"",category:"",byTitle:false})}
                Line {Layout.preferredWidth:1;Layout.preferredHeight:24}
                Meta {text:"排序 / SORT"}
                Click {text:"最近收藏";underline:!collection.byTitle;tint:collection.byTitle?app.muted:app.ink;onClicked:collection.filter({byTitle:false})}
                Click {text:"书名";underline:collection.byTitle;tint:collection.byTitle?app.ink:app.muted;onClicked:collection.filter({byTitle:true})}
            }
            Tabs {
                names:app.dataSet.categories
                chosen:collection.category?names.indexOf(collection.category):0
                onSelect:n=>collection.filter({category:n?names[n]:""})
            }
            Line {width:parent.width}
            RowLayout {
                width:parent.width;height:52*app.u
                Body {Layout.fillWidth:true;text:"共 "+app.dataSet.total+" 本  ·  当前显示 "+app.rows.length+" 本"}
                Pager {current:app.dataSet.page}
            }
            Empty {
                visible:!app.rows.length
                text:collection.category||app.routeArgs.query?"没有匹配的收藏，请更换关键词或重置筛选。":"暂无收藏，可在图书详情页点击书签添加。"
            }
            Repeater {model:app.rows;BookRow {required property var modelData;record:modelData}}
            Pager {anchors.horizontalCenter:parent.horizontalCenter;current:app.dataSet.page}
        }
    }
    Component {
        id:favoritePage
        Sheet {
            id:archive
            inset:width*.022
            readonly property color accent:app.day?"#b51b1b":"#ff4742"
            Item {
                width:parent.width;height:Math.max(archive.height*.31,banner.y+banner.height+24*app.u)
                ReturnLink {id:profileBack;anchors.left:parent.left;y:14*app.u;text:"← 返回个人中心"}
                Rectangle {y:banner.y;width:1;height:banner.height;color:archive.accent}
                Column {
                    id:banner;x:26*app.u;y:profileBack.y+profileBack.height+18*app.u;spacing:4*app.u
                    Meta {text:"USER COLLECTION / 个人中心";font.family:app.sans;size:11;tracking:1.8}
                    Txt {text:"我的收藏";size:64;font.bold:true;tracking:3}
                    Txt {text:"PERSONAL ARCHIVE";font.family:app.roman;size:26}
                    Meta {text:"PRESERVING KNOWLEDGE / 守护文明之光";font.family:app.sans;tracking:5;size:13;topPadding:6}
                }
            }
            RowLayout {
                width:parent.width;spacing:24*app.u
                Txt {text:"虚拟书架 / Digital Spines";size:32;font.bold:true}
                Line {Layout.fillWidth:true}
                Meta {text:"METAPHOR: VERTICALITY";font.family:app.sans;size:12;tracking:2}
            }
            Item {
                width:parent.width;height:Math.max(36,38*app.u)
                Click {
                    anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
                    text:"→";size:24;underline:false;width:44*app.u
                    Accessible.name:"查看全部收藏"
                    ToolTip.visible:hovered||visualFocus
                    ToolTip.text:"查看全部收藏"
                    onClicked:app.go("allFavorites")
                }
            }
            Empty {visible:!app.rows.length;text:"还没有收藏。点击图书详情页右上角的书签，即可将图书加入书架。"}
            Repeater {
                model:app.rows.length?1:0
                Column {
                    id:bank
                    width:parent.width
                    readonly property var books:app.rows
                    readonly property int count:books.length
                    property int active:-1
                    readonly property real expanded:count===1?width:Math.max(width/count,width*2.55/(count+1.55))
                    readonly property real collapsed:(width-expanded)/Math.max(1,count-1)
                    Row {
                        width:parent.width;height:Math.max(345,archive.height*.565)
                        Repeater {
                            model:bank.books
                            AbstractButton {
                                id:volume
                                required property int index
                                required property var modelData
                                readonly property bool openBook:bank.active===index
                                readonly property string code:"BOOK / "+String(modelData.id).padStart(4,"0")
                                width:bank.active<0?bank.width/bank.count:openBook?bank.expanded:bank.collapsed
                                Behavior on width {NumberAnimation {duration:340;easing.type:Easing.InOutCubic}}
                                height:parent.height;clip:true;padding:0
                                text:modelData.title
                                hoverEnabled:true
                                function updateActive(){
                                    if(hovered||visualFocus) bank.active=index
                                    else if(openBook) bank.active=-1
                                }
                                onHoveredChanged:updateActive()
                                onVisualFocusChanged:updateActive()
                                onClicked:app.detail(modelData.id)
                                HoverHandler {cursorShape:Qt.PointingHandCursor}
                                background:Rectangle {
                                    color:volume.openBook?(app.day?"#f5f4f1":"#111111"):app.paper
                                    border.color:app.line;border.width:1
                                    Rectangle {width:2;height:parent.height;visible:volume.openBook;color:archive.accent}
                                }
                                Item {
                                    anchors.fill:parent
                                    opacity:volume.openBook?0:1
                                    Behavior on opacity {NumberAnimation {duration:130}}
                                    Meta {
                                        id:stamp
                                        x:parent.width*.82;y:parent.height*.045
                                        text:volume.code;color:archive.accent;size:13;tracking:1
                                        rotation:90;transformOrigin:Item.TopLeft
                                    }
                                    Column {
                                        x:stamp.x-width-22*app.u;y:stamp.y;width:30*app.u
                                        height:parent.height*.9;clip:true
                                        Repeater {
                                            model:volume.text.match(/[A-Za-z0-9+#.]+|./g)||[]
                                            Item {
                                                id:glyph
                                                required property string modelData
                                                readonly property bool latin:/^[A-Za-z0-9+#.]/.test(modelData)
                                                width:parent.width;height:latin?symbol.implicitWidth:25*app.u
                                                Txt {
                                                    id:symbol;anchors.centerIn:parent
                                                    text:glyph.modelData;size:24;rotation:glyph.latin?90:0
                                                    font.family:glyph.latin?app.roman:app.serif
                                                }
                                            }
                                        }
                                    }
                                }
                                Item {
                                    width:bank.expanded;height:parent.height
                                    opacity:volume.openBook?1:0
                                    Behavior on opacity {NumberAnimation {duration:230}}
                                    readonly property real pad:Math.max(14,20*app.u)
                                    Image {
                                        id:jacket
                                        anchors.horizontalCenter:parent.horizontalCenter
                                        y:parent.pad;width:parent.width-2*parent.pad;height:parent.height*.61
                                        source:volume.openBook && volume.modelData.cover?volume.modelData.cover:""
                                        asynchronous:true;fillMode:Image.PreserveAspectFit
                                        sourceSize.height:900
                                    }
                                    Rectangle {
                                        visible:jacket.status!==Image.Ready
                                        anchors.horizontalCenter:parent.horizontalCenter
                                        y:jacket.y;height:jacket.height;width:height*.72
                                        color:app.panel;border.color:app.line
                                        Meta {x:12;y:12;size:11;text:volume.modelData.category;width:parent.width-24}
                                        Txt {
                                            anchors.centerIn:parent;width:parent.width*.82
                                            horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap
                                            maximumLineCount:4;size:19;text:volume.text;lineHeight:1.2
                                        }
                                        Line {anchors.horizontalCenter:parent.horizontalCenter;y:parent.height*.88;width:parent.width*.24;color:archive.accent}
                                    }
                                    Column {
                                        x:parent.pad;width:parent.width-2*x
                                        anchors.bottom:parent.bottom;anchors.bottomMargin:parent.pad
                                        spacing:6*app.u
                                        Meta {text:volume.code;color:archive.accent;size:13}
                                        Txt {width:parent.width;text:volume.text;size:24}
                                        Txt {width:parent.width;text:volume.modelData.author;size:15;color:app.muted;font.family:app.sans}
                                        Txt {
                                            width:parent.width;size:14;color:app.muted;font.family:app.sans
                                            text:(volume.modelData.savedAt?"收藏于 "+volume.modelData.savedAt+"   /   ":"")+volume.modelData.category
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Space {amount:26}
                }
            }
        }
    }
    component LoanRanking: Column {
        id:chart
        readonly property var entries:app.dataSet.ranking||[]
        readonly property real peak:entries.length?Math.max(1,entries[0].count):1
        readonly property color accent:app.day?"#00754a":"#00cc76"
        readonly property color secondary:app.day?"#48627a":"#849bb1"
        width:parent.width
        Space {amount:32}
        Txt {text:"热门借书榜";size:22;tracking:5;font.family:app.sans}
        Space {amount:7}
        Item {
            width:parent.width;height:20*app.u
            Meta {text:"全馆累计借出  /  MOST BORROWED";size:12;color:chart.secondary;font.family:app.sans}
            Meta {anchors.right:parent.right;visible:chart.entries.length>0
                text:chart.entries.length===1?"RANKING 01":"RANKING 01–0"+chart.entries.length
                size:12;color:chart.secondary;font.family:app.sans}
        }
        Space {amount:14}
        Row {
            visible:!chart.entries.length;spacing:20
            Body {height:48;text:app.dataSet.rankingError||"暂无借出记录。"}
            Click {visible:!!app.dataSet.rankingError;text:"重试";anchors.verticalCenter:parent.verticalCenter;onClicked:app.reload()}
        }
        Repeater {
            model:chart.entries
            AbstractButton {
                id:rank
                required property int index
                required property var modelData
                readonly property bool highlighted:hovered||visualFocus
                width:chart.width;height:Math.max(60,78*app.u);padding:0;hoverEnabled:true
                Accessible.name:modelData.title+"，累计借出 "+modelData.count+" 次"
                onClicked:app.detail(modelData.id)
                HoverHandler {cursorShape:Qt.PointingHandCursor}
                ToolTip.visible:hovered && (rankingBookName.truncated||writer.truncated)
                ToolTip.delay:450
                ToolTip.text:modelData.title+"  ·  "+modelData.author
                background:Item {}
                contentItem:Item {
                    Txt {
                        text:"0"+(rank.index+1);height:parent.height;size:26
                        font.family:app.roman;font.italic:true;color:rank.highlighted?app.ink:chart.secondary
                    }
                    Item {
                        id:track
                        x:Math.max(46,58*app.u);width:parent.width-x-writer.width-24*app.u
                        height:42*app.u;anchors.verticalCenter:parent.verticalCenter
                        Txt {
                            id:rankingBookName
                            x:rank.highlighted?5:0;width:amount.x-x-16;height:parent.height-6
                            text:rank.modelData.title;size:19;font.family:app.sans;font.bold:true
                            Behavior on x {NumberAnimation {duration:140}}
                        }
                        Row {
                            id:amount;anchors.right:parent.right;height:parent.height-6;spacing:12*app.u
                            Txt {height:parent.height;text:String(rank.modelData.count);size:14;color:chart.accent;tracking:1}
                            Meta {height:parent.height;text:"BORROWS";size:13;font.family:app.sans}
                        }
                        Rectangle {
                            anchors.bottom:parent.bottom;width:parent.width;height:2*app.u;color:app.line
                            Rectangle {height:parent.height;width:parent.width*rank.modelData.count/chart.peak;color:chart.accent}
                        }
                    }
                    Txt {
                        id:writer;anchors.right:parent.right;width:parent.width*.145;height:parent.height
                        horizontalAlignment:Text.AlignRight;color:chart.secondary;font.family:app.sans
                        text:rank.modelData.author||"—";size:13
                    }
                }
            }
        }
        Space {amount:18}
        Line {width:parent.width}
    }
    Component {
        id:shelfPage
        Sheet {
            id:shelf
            readonly property bool browse:app.route==="browse"
            readonly property var filtered:browse && app.routeArgs.tab?app.rows.filter(b=>b.category===app.dataSet.categories[app.routeArgs.tab]):app.rows
            Header {
                title:shelf.browse?"分类浏览":"推荐阅读"
                english:shelf.browse?"BROWSE BY SUBJECT":"RECOMMENDED"
                count:String(shelf.filtered.length).padStart(2,"0");backLabel:"返回"
            }
            LoanRanking {visible:!shelf.browse}
            Tabs {
                names:shelf.browse?app.dataSet.categories:["馆员精选 / STAFF PICKS","为你推荐 / FOR YOU"]
                onSelect:n=>app.refine({tab:n,offset:shelf.browse?0:shelf.contentY})
            }
            Empty {visible:!shelf.filtered.length;text:"暂无相关图书。"}
            Repeater {model:shelf.filtered
                BookRow {required property var modelData;record:modelData}
            }
        }
    }
    component PinTag: Rectangle {
        color:"#ffe434";width:76*app.u+10;height:23*app.u
        Txt {anchors.centerIn:parent;text:"TOP / 置顶";size:12;color:"#151400";font.bold:true}
    }
    Component {
        id:noticeList
        Sheet {
            Header {title:"公告与资讯";english:"NOTICES";backLabel:"返回总览"}
            Space {}
            Empty {visible:!app.rows.length}
            Timer {
                running:true;interval:15000;repeat:true
                onTriggered:{
                    let r=app.api.request("notices",{})
                    if(!r.error && !r.offline)app.dataSet=r
                }
            }
            Repeater {
                model:app.rows
                AbstractButton {
                    id:notice
                    required property var modelData
                    required property int index
                    width:parent.width;height:Math.max(72,86*app.u)
                    hoverEnabled:true;Accessible.name:modelData.title
                    onClicked:app.go("article",{id:modelData.id})
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                    background:Rectangle {
                        color:notice.hovered||notice.visualFocus?Qt.alpha(app.ink,.045):"transparent"
                        Line {width:parent.width;anchors.bottom:parent.bottom}
                    }
                    contentItem:Item {
                        Meta {height:parent.height;text:String(notice.index+1).padStart(3,"0")}
                        Rectangle {x:parent.width*.072-20;anchors.verticalCenter:parent.verticalCenter
                            width:6;height:6;radius:3;color:app.ink;visible:!!notice.modelData.unread}
                        Txt {
                            id:captionText;x:parent.width*.072+(notice.hovered?6:0);height:parent.height
                            width:Math.min(implicitWidth,parent.width*.90-stampText.width-(pin.visible?pin.width+24:0)-40)
                            size:21;text:notice.modelData.title
                            Behavior on x {NumberAnimation {duration:150}}
                        }
                        PinTag {id:pin;visible:!!notice.modelData.pinned;x:captionText.x+captionText.width+14;anchors.verticalCenter:parent.verticalCenter}
                        Body {id:stampText;anchors.right:parent.right;anchors.rightMargin:32;height:parent.height;text:notice.modelData.meta.slice(0,10)}
                        Txt {anchors.right:parent.right;height:parent.height;text:"→";opacity:notice.hovered?1:0
                            Behavior on opacity {NumberAnimation {duration:140}}}
                    }
                }
            }
        }
    }
    Component {
        id:articlePage
        Sheet {
            id:article
            inset:0
            readonly property var entry:app.dataSet.article||({})
            readonly property int position:app.rows.findIndex(n=>n.id===entry.id)
            property date now:new Date()
            Timer {running:true;repeat:true;interval:1000;onTriggered:article.now=new Date()}
            Component.onCompleted:{
                if(entry.unread){
                    let result=app.api.request("readNotice",{id:entry.id,revision:entry.revision})
                    if(result.offline)app.connectionWarning()
                    else if(result.error)app.showDialog("标记已读失败","NOTICE",result.error)
                }
            }
            Item {
                width:parent.width;height:Math.max(article.height,info.y+info.height+70,story.y+story.height+80)
                Rectangle {id:divider;x:Math.max(220,parent.width*.205);width:1;height:parent.height;color:app.line}
                Column {
                    id:info;x:parent.width*.024;y:76*app.u;width:divider.x-2*x;spacing:12*app.u
                    Click {text:"← 公告详情";onClicked:app.back();underline:false;tint:app.muted}
                    Space {amount:54}
                    Meta {width:parent.width;text:"REFERENCE / 索引编号";size:11}
                    Txt {text:"REF-"+(article.entry.meta||"").slice(0,4)+"-"+String(article.entry.id).padStart(3,"0")}
                    Space {amount:32}
                    Meta {width:parent.width;text:"PUBLISHED / 发布时间";size:11}
                    Body {width:parent.width;text:article.entry.meta||"";color:app.ink}
                    Space {amount:32;visible:!!article.entry.department}
                    Meta {width:parent.width;text:"DEPARTMENT / 发布部门";size:11;visible:!!article.entry.department}
                    Body {width:parent.width;text:article.entry.department||"";visible:!!text;color:app.ink}
                    Space {amount:32;visible:!!(article.entry.links||[]).length}
                    Meta {width:parent.width;text:"ATTACHMENTS / 附件清单";size:11;visible:!!(article.entry.links||[]).length}
                    Repeater {
                        model:article.entry.links||[]
                        Click {
                            required property string modelData
                            width:info.width;text:"↗  "+(modelData.trim().split("/").pop()||modelData);size:13
                            ToolTip.visible:hovered;ToolTip.text:modelData
                            onClicked:if(!/^https:\/\//i.test(modelData.trim())||!Qt.openUrlExternally(modelData.trim()))
                                app.showDialog("无法打开附件","ATTACHMENT","请检查附件链接。")
                        }
                    }
                }
                Column {
                    id:story;x:divider.x+parent.width*.06;y:info.y
                    width:Math.min(parent.width-x-app.margin,Math.max(640*app.u,parent.width*.52))
                    spacing:26*app.u
                    Row {spacing:18
                        Meta {text:"ANNOUNCEMENT  /  公告正文";size:12}
                        PinTag {visible:!!article.entry.pinned}
                    }
                    Txt {width:parent.width;text:article.entry.title||"";size:37;wrapMode:Text.Wrap;elide:Text.ElideNone}
                    Space {amount:26}
                    Repeater {
                        model:(article.entry.text||"").split(/\r?\n/).filter(p=>p.trim())
                        RowLayout {
                            required property string modelData
                            readonly property bool heading:/^[一二三四五六七八九十百]+、/.test(modelData.trim()) && modelData.length<45
                            width:story.width;spacing:24
                            Txt {Layout.fillWidth:!parent.heading;Layout.maximumWidth:story.width
                                text:parent.modelData;wrapMode:Text.Wrap;elide:Text.ElideNone
                                size:parent.heading?16:18;lineHeight:1.85;font.bold:parent.heading
                                color:parent.heading?app.ink:app.muted}
                            Line {visible:parent.heading;Layout.fillWidth:true}
                        }
                    }
                    Space {amount:46}
                    Line {width:parent.width}
                    Meta {text:"RELATED ARCHIVES / 相关索引";visible:app.rows.length>1}
                    Repeater {
                        model:[article.position-1,article.position+1].filter(i=>i>=0 && i<app.rows.length)
                        Column {
                            required property int modelData
                            readonly property var other:app.rows[modelData]||({})
                            width:story.width
                            RowLayout {
                                width:parent.width
                                Click {Layout.fillWidth:true;text:(parent.parent.modelData<article.position?"← 上一篇   ":"→ 下一篇   ")+parent.parent.other.title
                                    underline:false;onClicked:app.load("article",{id:parent.parent.other.id})}
                                Meta {text:(parent.parent.other.meta||"").slice(0,10)}
                            }
                            Line {width:parent.width}
                        }
                    }
                    Click {text:"← 返回公告列表";onClicked:app.back()}
                }
                Meta {anchors.right:parent.right;anchors.rightMargin:app.margin;anchors.bottom:parent.bottom
                    text:Qt.formatDateTime(article.now,"yyyy.MM.dd   HH:mm:ss");size:11}
            }
        }
    }
    Component {
        id:newsPage
        Sheet {
            id:feed
            property bool notices:app.route==="notices"
            property bool purchases:app.route==="purchases"
            Header {title:feed.notices?"公告与资讯":feed.purchases?"我的荐购":"个人消息"
                english:feed.notices?"NOTICES":feed.purchases?"PURCHASE REQUESTS":"MY MESSAGES"
                backLabel:feed.notices?"返回总览":"返回"}
            Space {}
            Click {text:"提交荐购  /  NEW REQUEST";visible:feed.purchases;onClicked:app.purchase(null)}
            Empty {visible:!app.rows.length}
            Repeater {
                model:app.rows
                Column {
                    id:news
                    required property var modelData
                    property bool expanded:!!modelData.id && (app.routeArgs.openMessages||[]).includes(modelData.id)
                    property bool unread:!!modelData.unread
                    width:parent.width;spacing:18
                    Space {amount:8}
                    Meta {text:(news.unread?"●   未读     ":"")+news.modelData.meta;color:news.unread?app.amber:app.muted}
                    RowLayout {
                        width:parent.width
                        Txt {text:news.modelData.title;size:24;Layout.fillWidth:true;wrapMode:Text.Wrap}
                        Click {text:news.expanded?"收起  −":"展开  ＋"
                            onClicked:{
                                news.expanded=!news.expanded
                                if(app.route==="messages"){
                                    let ids=app.routeArgs.openMessages||[]
                                    app.routeArgs.openMessages=news.expanded?ids.concat(news.modelData.id):ids.filter(id=>id!==news.modelData.id)
                                }
                                if(news.unread && news.expanded){
                                    const r=app.api.request("read",{id:news.modelData.id})
                                    if(r.offline)app.connectionWarning()
                                    else if(r.error)app.showDialog("标记已读失败","MESSAGE",r.error)
                                    else news.unread=false
                                }
                            }
                        }
                    }
                    Body {width:parent.width*.85;visible:news.expanded;text:news.modelData.text;size:16;lineHeight:1.65}
                    Click {
                        visible:news.expanded && !!news.modelData.arrivalBook
                        text:"查看馆藏  ·  VIEW BOOK  →"
                        onClicked:app.detail(news.modelData.arrivalBook)
                    }
                    Space {amount:5}
                    Line {width:parent.width}
                }
            }
        }
    }
    Component {
        id:profilePage
        Item {
            id:archives
            readonly property var info:app.dataSet
            readonly property real edge:width*.035
            readonly property real topY:height*.157
            readonly property real span:height*.716
            readonly property real slant:Math.min(width*.063,span*.18)
            readonly property real step:(width*.735-slant)/5
            Click {
                x:archives.edge;y:parent.height*.033;size:17
                text:"← 返回总览  ·  BACK TO OVERVIEW"
                onClicked:app.enter("home",0)
            }
            Click {
                anchors.right:parent.right;anchors.rightMargin:archives.edge
                y:parent.height*.033;size:18;text:"退出登录  ↗";onClicked:app.signOut()
            }
            Item {
                x:archives.edge;y:archives.topY;width:archives.width*.184;height:archives.span
                Meta {width:parent.width*1.18;text:"PERSONAL ARCHIVES";size:19;tracking:4;fontSizeMode:Text.HorizontalFit}
                Txt {y:parent.height*.042;text:"个人中心";size:51;tracking:10}
                Txt {
                    y:parent.height*.627;width:parent.width
                    text:archives.info.name;size:44;tracking:5;fontSizeMode:Text.HorizontalFit
                }
                Meta {
                    y:parent.height*.73;width:parent.width;size:20;tracking:2
                    text:archives.info.type+"    /    "+archives.info.account;fontSizeMode:Text.HorizontalFit
                }
                Line {width:parent.width;y:parent.height*.82;color:app.muted}
                Repeater {
                    model:["在借","逾期"]
                    Item {
                        required property int index
                        required property string modelData
                        width:parent.width;y:parent.height*(.87+.08*index)
                        Txt {text:parent.modelData;size:20;tracking:3}
                        Meta {
                            anchors.right:parent.right;size:20
                            color:parent.index && archives.info.overdue?app.danger:app.ink
                            text:(parent.index?archives.info.overdue:archives.info.borrowed+" / "+archives.info.limit)+" 册"
                        }
                    }
                }
            }
            Repeater {
                model:[["我的借阅","LOANS","loans","borrowed"],["预约与排队","QUEUE","requests","queued"],
                       ["我的收藏","SAVED","favorites","saved"],["个人消息","MAIL","messages","mail"],
                       ["荐购记录","SUGGEST","purchases","suggested"]]
                AbstractButton {
                    id:tile
                    required property var modelData
                    required property int index
                    readonly property real skew:archives.slant
                    readonly property real unit:archives.step
                    readonly property real inset:unit*.116
                    readonly property var count:archives.info[modelData[3]]
                    readonly property bool lit:hovered||visualFocus
                    x:archives.width*.242+index*unit;y:archives.topY
                    width:unit+skew;height:archives.span
                    hoverEnabled:true
                    text:modelData[0]
                    onClicked:app.go(modelData[2])
                    // Adjacent bounding boxes overlap. Match the hit area to the slanted sides.
                    containmentMask:QtObject {
                        function contains(point:point):bool {
                            const dx=point.x-tile.skew*(1-point.y/tile.height)
                            return point.y>=0 && point.y<tile.height && dx>=0 && dx<tile.unit
                        }
                    }
                    background:Canvas {
                        id:art
                        property color stroke:tile.visualFocus?app.amber:tile.lit?app.ink:app.line
                        property color ink:app.ink
                        onStrokeChanged:requestPaint()
                        onInkChanged:requestPaint()
                        onWidthChanged:requestPaint()
                        onHeightChanged:requestPaint()
                        onPaint:{
                            const p=getContext("2d")
                            p.reset()
                            const s=tile.skew,w=tile.unit,h=height
                            p.beginPath()
                            p.moveTo(s,.5);p.lineTo(width-.5,.5);p.lineTo(w,h-.5);p.lineTo(.5,h-.5);p.closePath()
                            p.strokeStyle=stroke;p.lineWidth=1;p.stroke()
                            if(tile.lit){p.fillStyle=Qt.rgba(ink.r,ink.g,ink.b,tile.pressed ? .12 : .055);p.fill()}
                            p.strokeStyle=ink
                            const r=Math.min(w*.104,24*app.u)
                            function line(x1,y1,x2,y2){
                                p.beginPath();p.moveTo(x1,y1);p.lineTo(x2,y2);p.stroke()
                            }
                            p.save()
                            p.translate(s*.91+w*.31,h*.093)
                            if(tile.index===3){
                                p.strokeRect(-1.15*r,-.75*r,2.3*r,1.5*r)
                                line(-1.15*r,-.75*r,0,0);line(0,0,1.15*r,-.75*r)
                            }else{
                                if(tile.index===0)p.strokeRect(-r,-r,2*r,2*r)
                                if(tile.index===1){p.beginPath();p.arc(0,0,r,0,2*Math.PI);p.stroke()}
                                if(tile.index===2)line(-1.1*r,1.15*r,1.1*r,1.15*r)
                                if(tile.index===4){line(-.38*r,0,.38*r,0);line(0,-.38*r,0,.38*r)}
                                const d=r*(tile.index<2 ? .57 : .7)
                                p.rotate(Math.PI/4);p.strokeRect(-d,-d,2*d,2*d)
                            }
                            p.restore()
                            p.translate(s*.08+w*.48,h*.92)
                            const a=r*.55
                            line(-a,a,a,-a);line(0,-a,a,-a);line(a,-a,a,0)
                        }
                    }
                    Meta {
                        x:tile.skew*.34+tile.inset;y:parent.height*.655
                        text:"0"+(tile.index+1)+" / "+tile.modelData[1];size:15;tracking:2
                    }
                    Txt {
                        x:tile.skew*.30+tile.inset;y:parent.height*.695;width:tile.unit-2*tile.inset
                        text:tile.text+"  [ "+(tile.count===undefined?"—":tile.count)+" ]"
                        size:22;tracking:1;fontSizeMode:Text.HorizontalFit
                    }
                    Txt {
                        x:tile.skew*.23+tile.inset;y:parent.height*.77
                        color:app.muted;size:16;tracking:1
                        text:tile.index===1&&archives.info.pending?"· "+archives.info.pending+" 本待取书":
                            tile.index===3&&archives.info.unread?"· "+archives.info.unread+" 条未读":""
                    }
                }
            }
        }
    }
}
