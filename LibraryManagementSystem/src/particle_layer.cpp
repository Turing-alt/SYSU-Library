#include "particle_layer.h"
#include <QEvent>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDir>
#include <QPointer>
#include <QUrl>
#include <QTimer>
#ifdef Q_OS_WIN
#include <windows.h>
#include <WebView2.h>

namespace {
template<class Interface,class First,class Second> class Handler final : public Interface {
    LONG refs=1;
    IID iid{};
    std::function<void(First,Second)> fn;
public:
    Handler(const wchar_t *guid,decltype(fn) f):fn(std::move(f)){IIDFromString(guid,&iid);}
    ULONG STDMETHODCALLTYPE AddRef() override {return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override {
        auto n=InterlockedDecrement(&refs);
        if(!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID key,void **out) override {
        if(!out) return E_POINTER;
        *out=nullptr;
        if(key!=IID_IUnknown && key!=iid) return E_NOINTERFACE;
        *out=static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(First a,Second b) override {fn(a,b);return S_OK;}
};
using EnvironmentHandler=Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,HRESULT,ICoreWebView2Environment*>;
using ControllerHandler=Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>;
using MessageHandler=Handler<ICoreWebView2WebMessageReceivedEventHandler,ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs*>;
}
#endif

ParticleLayer::ParticleLayer(QWidget *owner):QWidget(owner)
{
    hide();
    owner->installEventFilter(this);
}
ParticleLayer::~ParticleLayer()
{
#ifdef Q_OS_WIN
    if(controller) controller->Close();
    if(web) web->Release();
    if(controller) controller->Release();
#endif
}

void ParticleLayer::initialize()
{
#ifdef Q_OS_WIN
    using Create=decltype(&CreateCoreWebView2EnvironmentWithOptions);
    const auto path=QCoreApplication::applicationDirPath();
    static auto dll=LoadLibraryW((path+"/WebView2Loader.dll").toStdWString().c_str());
    if(!dll) return;
    auto create=reinterpret_cast<Create>(GetProcAddress(dll,"CreateCoreWebView2EnvironmentWithOptions"));
    if(!create) return;
    QPointer<ParticleLayer> self(this);
    const auto hwnd=reinterpret_cast<HWND>(winId());
    const auto url=QUrl::fromLocalFile(path+"/particles/index.html").toString(QUrl::FullyEncoded);
    auto env=new EnvironmentHandler(L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}",
        [self,hwnd,url](HRESULT result,ICoreWebView2Environment *environment){
        if(!self || FAILED(result) || !environment) return;
        auto handler=new ControllerHandler(L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}",
            [self,url](HRESULT status,ICoreWebView2Controller *c){
            if(!self || FAILED(status) || !c) return;
            c->AddRef();
            self->controller=c;
            if(FAILED(c->get_CoreWebView2(&self->web)) || !self->web) return;
            ICoreWebView2Settings *settings=nullptr;
            if(SUCCEEDED(self->web->get_Settings(&settings)) && settings) {
                settings->put_AreDefaultContextMenusEnabled(FALSE);
                settings->put_AreDevToolsEnabled(FALSE);
                settings->put_IsZoomControlEnabled(FALSE);
                settings->Release();
            }
            auto message=new MessageHandler(L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}",
                [self](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs *args){
                LPWSTR value=nullptr;
                if(!self || FAILED(args->TryGetWebMessageAsString(&value))) return;
                self->ready=QString::fromWCharArray(value)=="ready";
                CoTaskMemFree(value);
                self->setScene(self->scene,self->light);
                emit self->availabilityChanged();
            });
            EventRegistrationToken token{};
            self->web->add_WebMessageReceived(message,&token);
            message->Release();
            self->updateArea();
            self->web->Navigate(url.toStdWString().c_str());
        });
        environment->CreateCoreWebView2Controller(hwnd,handler);
        handler->Release();
    });
    auto data=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/ParticleCache";
    QDir().mkpath(data);
    create(nullptr,QDir::toNativeSeparators(data).toStdWString().c_str(),nullptr,env);
    env->Release();
#endif
}

bool ParticleLayer::eventFilter(QObject *obj,QEvent *event)
{
    if(obj==parentWidget() && (event->type()==QEvent::Resize || event->type()==QEvent::Show
        || event->type()==QEvent::DevicePixelRatioChange)) updateArea();
    return false;
}
void ParticleLayer::setScene(QString name,bool day)
{
    scene=name;
    light=day;
    if(!started && !scene.isEmpty()) {
        started=true;
        updateArea();
        initialize();
    }
    updateArea();
    setVisible(ready && !scene.isEmpty());
    if(isVisible()) raise();
#ifdef Q_OS_WIN
    if(controller) controller->put_IsVisible(!scene.isEmpty());
    if(ready && !scene.isEmpty()) {
        auto state=(scene=="results"?QString("search-results"):scene)+(light?":light":":dark");
        web->PostWebMessageAsString(state.toStdWString().c_str());
    }
#endif
}

void ParticleLayer::updateArea()
{
    if(!started) return;
    setGeometry(parentWidget()->rect());
    const int w=width(),h=height();
    // Clip the native WebView around Qt text, fields, controls and theme button.
    QRegion area;
    if(scene=="home") {
        area=QRect(qRound(w*.596),0,w*.405,h);
        // The rim extends left beneath STAFF PICKS. Keep the label and long titles clear.
        area+=QRect(w*.46,qRound(h*.637),w*.15,qRound(h*.045));
    }
    if(scene=="results") area=QRegion(w*.055,0,w*.326,h)-QRect(0,0,180,100);
    if(scene=="search") {
        int field=qMax(366,qRound(w*.315));
        area=QRegion(0,0,w,h)-QRect(0,0,180,100)-QRect((w-field)/2-4,h/2-38,field+8,76);
        for(auto pos:{QPointF(.168,.12),QPointF(.188,.57),QPointF(.277,.31),
                      QPointF(.728,.25),QPointF(.866,.14),QPointF(.848,.48)})
            area-=QRect(w*pos.x()-17,h*pos.y()-4,35,qMax(165,int(h*.205)));
    }
    area-=QRect(w-88,h-90,88,90);
    if(!area.isEmpty()) setMask(area);
#ifdef Q_OS_WIN
    if(controller) {
        RECT bounds{};
        GetClientRect(reinterpret_cast<HWND>(winId()),&bounds);
        controller->put_Bounds(bounds);
    }
#endif
}
