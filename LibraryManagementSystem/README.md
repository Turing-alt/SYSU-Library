# 中山大学图书馆管理系统

项目包含两个 Windows 程序。读者和管理员使用 `LibraryDesk.exe`，自助借还机使用 `LibraryKiosk.exe`。两个程序都链接同一个 C++ 静态库 `library_backend`，通过 Qt SQL 的 QMYSQL 驱动直接访问已有的 MySQL 数据库。

以下路径均以仓库根目录为起点。

## 第一次在自己的电脑上运行

1. 安装 Qt 6 的 MinGW 64 位桌面套件、MinGW 编译器、CMake 和 Ninja。项目使用 C++17、Qt Widgets、Qt Quick Widgets、Qt Quick Controls 2、Qt SQL 和 Qt Network，已验证的版本为 Qt 6.12.0。
2. 确认所选套件的 `plugins/sqldrivers/` 中有匹配的 `qsqlmysql.dll`，并且 `libmysql.dll` 及其依赖位于套件的 `bin/` 或系统运行库搜索路径中。
3. 在 Qt Creator 中分别打开下表的两个工程。每个工程选择本机的 Qt MinGW 64 位套件，点击“配置项目”，按 `Ctrl+B` 构建。任一工程都会自动编译所需的公共后端，无需单独打开后端工程。
4. 在 Qt Creator 中选择要运行的目标，按 `Ctrl+R`。也可以在构建成功后双击仓库根目录的启动脚本。

| Qt Creator 打开的文件 | 启动入口 | 编译输出 | 登录或使用方式 |
| --- | --- | --- | --- |
| [LibraryManagementSystem/CMakeLists.txt](CMakeLists.txt) | `启动图书馆窗口.cmd` | `LibraryManagementSystem/build/desktop/LibraryDesk.exe` | 连接 MySQL 后，使用读者学号、工号或管理员编号和相应密码登录 |
| [kiosk/CMakeLists.txt](../kiosk/CMakeLists.txt) | `启动自助借还机.cmd` | `kiosk/build/desktop/LibraryKiosk.exe` | 按提示输入 MySQL 密码，再用学号或工号和实体书条码办理借还 |

### 换电脑或交给队友

通过 Git 获取源码，或复制项目时排除 `build/` 和 `.qtcreator/`。每台电脑第一次使用时都要本地构建。两台电脑的 Qt 安装盘符、文件夹和 Windows 用户名可以不同，无需修改源码。

两个工程分别输出到各自的 `build/desktop/` 目录。每个 exe 旁边的同名 `.path` 文件记录本机 Qt 和编译器的运行库路径。两个 CMD 都调用 [launch-library.ps1](../launch-library.ps1)，临时设置运行环境并打开已有的 exe。CMD 不会自动编译，修改源码后请先重新构建。

修改公共后端后，请分别重新构建两个工程。每个工程独立保存构建缓存。不同套件及 Debug、Release 会写入同名程序。切换构建配置前先关闭正在运行的程序，再重新构建，避免同时编译。

## 可选的桌面端命令行构建

在仓库根目录运行以下命令只会构建读者和管理员共用的 Release 程序。自助机请按上表单独构建。

```powershell
& '.\LibraryManagementSystem\build-reader.ps1'
```

[编译脚本](build-reader.ps1) 适用于 Qt 在线安装器的标准目录结构。它会从 `QTDIR`、Qt Creator 套件记录、PATH 中的 qmake 和 Windows 的 Qt 安装记录里查找本机套件。自动选择时优先考虑装有 QMYSQL 的套件，同等条件下优先 Qt 6.12.0。脚本会打印选中的 Qt 和编译器目录，构建缓存保存在 `LibraryManagementSystem/build/reader/`。

如果安装位置没有被识别，或有多个套件需要手动选择，可使用 Qt Creator 直接选套件，也可用参数指定 Qt 安装目录或具体的 `mingw_64` 目录。示例中的路径请换成本机路径。

```powershell
& '.\LibraryManagementSystem\build-reader.ps1' -QtRoot 'E:\Qt'
```

显式传入的 `-QtRoot` 优先级最高，其次是环境变量 `QT_ROOT`。指定其中一项后，脚本只在指定位置查找。

## 数据库与账号

- 默认连接本机 `127.0.0.1:3306` 的 `图书馆管理系统`。使用前需已有与项目匹配的表结构和业务账号，程序启动时不会建库、建表或导入数据。
- MySQL 密码用于连接数据库，读者或管理员密码用于登录业务账号。自助机可通过 `LIBRARY_DB_HOST`、`LIBRARY_DB_PORT`、`LIBRARY_DB_NAME` 和 `LIBRARY_DB_USER` 指定连接目标。
- 不同电脑上的 `127.0.0.1` 分别指向各自的电脑。需要共享借还记录时，两端必须连接同一个 MySQL 实例和同一个数据库。操作后刷新另一个窗口即可读取最新数据。
- 公告置顶、发布部门、附件链接和已读版本需要扩展后的公告信息表、公告置顶锁和公告阅读记录表。

## 常用操作

- **读者端**可检索图书、查看推荐、收藏、预约、排队、续借和提交荐购。预约保留取书名额，实际借出后生成借阅记录。个人消息和全馆公告分别查看。
- **借还办理**支持现场借阅和预约取书。现场借阅时输入学号或工号及实体条码，选择预约记录时系统会带入读者信息。归还时核对在借记录并确认收到实体书，归还的书进入待上架清单。
- **馆藏管理**支持新增和编辑书目、登记实体册、上架和下架。每册都有独立条码。管理员可从馆藏管理进入待上架清单。
- **读者管理**支持登记、编辑、停用和启用账号。逾期禁借和账号停用分别管理。逾期读者还书后仍需管理员解封，解封不会启用已停用的账号。
- **管理员**还可以查询借阅记录、手动发送逾期提醒、管理公告和处理荐购。
- **自助机**供学生和教职工使用。选择借书或还书，输入学号或工号，再扫描或输入实体册的馆藏条码。每次核对并确认一册，请勿使用 ISBN。

## 代码入口

| 位置 | 用途 |
| --- | --- |
| [桌面端配置](CMakeLists.txt) | 构建读者与管理员共用的程序，链接公共后端 |
| [自助机配置](../kiosk/CMakeLists.txt) | 独立构建自助机，链接同一套后端源码 |
| [桌面端入口](src/main.cpp)、[主窗口](src/main_window.cpp) | 创建 Qt 应用、管理窗口和数据库连接 |
| [Reader.qml](src/qml/Reader.qml)、[Staff.qml](src/qml/Staff.qml) | 读者与管理员的 Qt Quick 界面 |
| [reader_scene.cpp](src/reader_scene.cpp)、[staff_scene.cpp](src/staff_scene.cpp) | 接收 QML 请求并调用 C++ 业务接口 |
| [公共后端](../backend/library.h) | 定义业务数据结构和 LibraryService 接口 |
| [自助机](../kiosk/kiosk_window.cpp) | Qt Widgets 自助借还窗口和操作流程 |
| [运行路径配置](../DesktopRuntime.cmake) | 设置各工程的 Windows 输出目录，生成本机运行库路径文件 |

粒子背景使用 Windows x64 WebView2 Runtime 和本地 Three.js 资源，运行环境不可用时使用 Qt 静态背景。第三方许可见 [粒子资源](resources/particles/LICENSE) 和 [WebView2](vendor/webview2/LICENSE.txt)。

## 启动问题排查

| 现象 | 处理方法 |
| --- | --- |
| CMD 提示找不到程序或 Qt | 关闭旧窗口，使用本机套件重新构建对应工程，确认 exe 与对应的 `.path` 同时存在 |
| 提示未找到 QMYSQL | 核对当前套件的驱动、MySQL 客户端库及其依赖是否齐全，确认位数和版本匹配 |
| 能打开窗口但无法连接数据库 | 检查 MySQL 服务、主机、端口、库名、数据库账号和密码 |
| Qt Creator 可运行，CMD 仍是旧版本 | 确认打开的是当前仓库的工程，重新构建对应目标，再从同一仓库启动 |
