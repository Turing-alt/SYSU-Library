-- MySQL 8.0.16+ 全新建库脚本，含公告功能和演示数据。
-- 仅在不存在同名库的实例上执行，遇错停止。已有同名库请使用增量升级脚本。
SET NAMES utf8mb4;
CREATE DATABASE `图书馆管理系统`
    DEFAULT CHARACTER SET utf8mb4
    DEFAULT COLLATE utf8mb4_0900_ai_ci;

USE `图书馆管理系统`;

CREATE TABLE IF NOT EXISTS `读者信息表` (
    `读者ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `学号或工号` VARCHAR(32) COLLATE utf8mb4_bin NOT NULL UNIQUE,
    `姓名` VARCHAR(50) NOT NULL,
    `读者类型` ENUM('学生', '教职工') NOT NULL DEFAULT '学生',
    `密码` VARCHAR(128) COLLATE utf8mb4_bin NOT NULL,
    `账号状态` ENUM('正常', '停用') NOT NULL DEFAULT '正常'
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `管理员信息表` (
    `管理员ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `姓名` VARCHAR(50) NOT NULL,
    `密码` VARCHAR(128) COLLATE utf8mb4_bin NOT NULL
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `图书信息表` (
    `书目ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `书名` VARCHAR(200) NOT NULL,
    `作者` VARCHAR(150) NOT NULL,
    `ISBN` VARCHAR(20),
    `出版社` VARCHAR(150),
    `分类` VARCHAR(50),
    `简介` TEXT,
    `封面路径` VARCHAR(512),
    `可借出数` INT UNSIGNED NOT NULL DEFAULT 0,
    `被预订数` INT UNSIGNED NOT NULL DEFAULT 0,
    `未上架数` INT UNSIGNED NOT NULL DEFAULT 0,
    `已借出数` INT UNSIGNED NOT NULL DEFAULT 0,
    `英文书名` VARCHAR(200) NULL,
    `出版年份` SMALLINT UNSIGNED NULL CHECK (`出版年份` BETWEEN 1 AND 9999),
    `页数` INT NULL CHECK (`页数` > 0),
    INDEX (`书名`),
    INDEX (`作者`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `实体书表` (
    `书目ID` INT UNSIGNED NOT NULL,
    `该书目第几本ID` INT UNSIGNED NOT NULL,
    `唯一条形码` VARCHAR(50) COLLATE utf8mb4_bin NOT NULL UNIQUE,
    `馆藏位置` VARCHAR(100),
    `状态` ENUM('待上架', '在架', '已借出', '已下架') NOT NULL DEFAULT '待上架',
    `该状态时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (`书目ID`, `该书目第几本ID`),
    INDEX (`书目ID`, `状态`),
    CHECK (`该书目第几本ID` > 0),
    FOREIGN KEY (`书目ID`) REFERENCES `图书信息表` (`书目ID`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `排队信息表` (
    `排队ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `读者ID` INT UNSIGNED NOT NULL,
    `书目ID` INT UNSIGNED NOT NULL,
    `排队状态` ENUM('排队中', '已转预约', '已取消') NOT NULL DEFAULT '排队中',
    `入队时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `办结时间` DATETIME,
    UNIQUE KEY `同一读者同书目的有效排队` (
        `书目ID`, (CASE WHEN `排队状态` = '排队中' THEN `读者ID` END)
    ),
    INDEX (`书目ID`, `排队状态`, `入队时间`, `排队ID`),
    CHECK (
        (`排队状态` = '排队中' AND `办结时间` IS NULL) OR
        (`排队状态` <> '排队中' AND `办结时间` IS NOT NULL AND `办结时间` >= `入队时间`)
    ),
    FOREIGN KEY (`读者ID`) REFERENCES `读者信息表` (`读者ID`),
    FOREIGN KEY (`书目ID`) REFERENCES `图书信息表` (`书目ID`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `预约信息表` (
    `预约ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `读者ID` INT UNSIGNED NOT NULL,
    `书目ID` INT UNSIGNED NOT NULL,
    `名额分配时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `取书截止时间` DATETIME NOT NULL,
    `预约状态` ENUM('待取书', '已取书', '已过期', '已取消') NOT NULL DEFAULT '待取书',
    `关联排队ID` INT UNSIGNED UNIQUE,
    UNIQUE KEY `同一读者同书目的待取书预约` (
        `书目ID`, (CASE WHEN `预约状态` = '待取书' THEN `读者ID` END)
    ),
    INDEX (`书目ID`, `预约状态`, `取书截止时间`),
    CHECK (`取书截止时间` > `名额分配时间`),
    FOREIGN KEY (`读者ID`) REFERENCES `读者信息表` (`读者ID`),
    FOREIGN KEY (`书目ID`) REFERENCES `图书信息表` (`书目ID`),
    FOREIGN KEY (`关联排队ID`) REFERENCES `排队信息表` (`排队ID`)
) ENGINE=InnoDB;

-- 实体书 ID 保存对应实体书的唯一条形码。
CREATE TABLE IF NOT EXISTS `借阅信息表` (
    `借阅ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `读者ID` INT UNSIGNED NOT NULL,
    `实体书ID` VARCHAR(50) COLLATE utf8mb4_bin NOT NULL,
    `借出时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `应还时间` DATETIME NOT NULL,
    `实际归还时间` DATETIME,
    `借出渠道` ENUM('自助机', '柜台现场', '预约核销') NOT NULL,
    `归还渠道` ENUM('自助机', '柜台'),
    `关联预约ID` INT UNSIGNED UNIQUE,
    续借次数 TINYINT UNSIGNED NOT NULL DEFAULT 0 CHECK (续借次数 <= 1),
    UNIQUE KEY `同一实体书的未归还借阅` (
        (CASE WHEN `实际归还时间` IS NULL THEN `实体书ID` END)
    ),
    INDEX (`读者ID`, `实际归还时间`),
    INDEX (`借出时间`),
    INDEX (`实际归还时间`),
    CHECK (`应还时间` > `借出时间`),
    CHECK (
        (`实际归还时间` IS NULL AND `归还渠道` IS NULL) OR
        (`实际归还时间` IS NOT NULL AND `归还渠道` IS NOT NULL AND `实际归还时间` >= `借出时间`)
    ),
    CHECK (
        (`借出渠道` = '预约核销' AND `关联预约ID` IS NOT NULL) OR
        (`借出渠道` <> '预约核销' AND `关联预约ID` IS NULL)
    ),
    FOREIGN KEY (`读者ID`) REFERENCES `读者信息表` (`读者ID`),
    FOREIGN KEY (`实体书ID`) REFERENCES `实体书表` (`唯一条形码`),
    FOREIGN KEY (`关联预约ID`) REFERENCES `预约信息表` (`预约ID`)
) ENGINE=InnoDB;

-- 第 9 批：同一笔逾期只需解封一次。已有九表的库可单独执行本段建表语句。
CREATE TABLE IF NOT EXISTS `逾期解封表` (
    `借阅ID` INT UNSIGNED PRIMARY KEY,
    `管理员ID` INT UNSIGNED NOT NULL,
    `解封时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (`借阅ID`) REFERENCES `借阅信息表` (`借阅ID`),
    FOREIGN KEY (`管理员ID`) REFERENCES `管理员信息表` (`管理员ID`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `荐购信息表` (
    `荐购ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `读者ID` INT UNSIGNED NOT NULL,
    `荐购书名` VARCHAR(200) NOT NULL,
    `作者` VARCHAR(150),
    `ISBN` VARCHAR(20),
    `理由` TEXT,
    `是否回复` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `回复` TEXT,
    关联书目ID INT UNSIGNED NULL,
    处理状态 ENUM('待处理','已采纳','未采纳') NOT NULL DEFAULT '待处理',
    提交时间 DATETIME NULL DEFAULT CURRENT_TIMESTAMP,
    已发送到书通知 TINYINT UNSIGNED NOT NULL DEFAULT 0,
    INDEX 荐购到书 (关联书目ID,处理状态,已发送到书通知),
    FOREIGN KEY (关联书目ID) REFERENCES 图书信息表(书目ID),
    CHECK (
        (`是否回复` = 0 AND `回复` IS NULL) OR
        (`是否回复` = 1 AND `回复` IS NOT NULL)
    ),
    FOREIGN KEY (`读者ID`) REFERENCES `读者信息表` (`读者ID`)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS 个人消息表 (
    消息ID INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    读者ID INT UNSIGNED NOT NULL,
    消息类型 ENUM('排队转预约','荐购到书','逾期提醒') NOT NULL,
    消息标题 VARCHAR(255) NOT NULL,
    消息内容 TEXT NOT NULL,
    关联书目ID INT UNSIGNED,
    关联预约ID INT UNSIGNED UNIQUE,
    关联荐购ID INT UNSIGNED UNIQUE,
    关联借阅ID INT UNSIGNED,
    发送时间 DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    是否已读 TINYINT UNSIGNED NOT NULL DEFAULT 0,
    INDEX 收件箱 (读者ID,发送时间,消息ID),
    INDEX 未读 (读者ID,是否已读),
    FOREIGN KEY (读者ID) REFERENCES 读者信息表(读者ID),
    FOREIGN KEY (关联书目ID) REFERENCES 图书信息表(书目ID),
    FOREIGN KEY (关联预约ID) REFERENCES 预约信息表(预约ID),
    FOREIGN KEY (关联荐购ID) REFERENCES 荐购信息表(荐购ID),
    FOREIGN KEY (关联借阅ID) REFERENCES 借阅信息表(借阅ID)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS `公告信息表` (
    `公告ID` INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    `标题` VARCHAR(200) NOT NULL,
    `正文` TEXT NOT NULL,
    `发布时间` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `发布人ID` INT UNSIGNED NULL,
    FOREIGN KEY (`发布人ID`) REFERENCES `管理员信息表` (`管理员ID`),
    INDEX (`发布时间`)
) ENGINE=InnoDB;

-- 第 14 批补充：同一读者对同一书目只能收藏一次，不关联实体册。
CREATE TABLE IF NOT EXISTS `图书收藏表` (
    `读者ID` INT UNSIGNED NOT NULL,
    `书目ID` INT UNSIGNED NOT NULL,
    `收藏时间` DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (`读者ID`, `书目ID`),
    INDEX (`读者ID`, `收藏时间`, `书目ID`),
    FOREIGN KEY (`读者ID`) REFERENCES `读者信息表` (`读者ID`),
    FOREIGN KEY (`书目ID`) REFERENCES `图书信息表` (`书目ID`)
) ENGINE=InnoDB;


START TRANSACTION;


-- 管理员 3 个，以管理员 ID 登录。密码统一为 admin123。
INSERT INTO `管理员信息表`
    (`姓名`, `密码`)
VALUES
    ('沈书宁', 'admin123'),
    ('周明岚', 'admin123'),
    ('许文舟', 'admin123');

-- 读者 20 个，含 18 名学生和 2 名教职工。密码统一为 reader123。
INSERT INTO `读者信息表`
    (`学号或工号`, `姓名`, `读者类型`, `密码`, `账号状态`)
VALUES
    ('202601001', '林子墨', '学生', 'reader123', '正常'),
    ('202601002', '陈雨桐', '学生', 'reader123', '正常'),
    ('202601003', '赵思源', '学生', 'reader123', '正常'),
    ('202601004', '周若溪', '学生', 'reader123', '正常'),
    ('202601005', '王嘉树', '学生', 'reader123', '正常'),
    ('202601006', '李沐晴', '学生', 'reader123', '正常'),
    ('202601007', '徐知远', '学生', 'reader123', '正常'),
    ('202601008', '杨舒然', '学生', 'reader123', '正常'),
    ('202601009', '郑安禾', '学生', 'reader123', '正常'),
    ('202601010', '孙亦航', '学生', 'reader123', '正常'),
    ('202601011', '何雨薇', '学生', 'reader123', '正常'),
    ('202601012', '蒋星辰', '学生', 'reader123', '正常'),
    ('202601013', '唐语乔', '学生', 'reader123', '正常'),
    ('202601014', '方景和', '学生', 'reader123', '正常'),
    ('202601015', '宋清妍', '学生', 'reader123', '正常'),
    ('202601016', '韩文睿', '学生', 'reader123', '正常'),
    ('202601017', '冯可欣', '学生', 'reader123', '正常'),
    ('202601018', '顾一鸣', '学生', 'reader123', '正常'),
    ('T2026001', '陆文清', '教职工', 'reader123', '正常'),
    ('T2026002', '程静宜', '教职工', 'reader123', '正常');

-- 虚拟书目 50 种。ISBN、英文译名、年份及页数是课程演示数据。
INSERT INTO `图书信息表`
    (`书名`, `作者`, `ISBN`, `出版社`, `分类`, `简介`, `封面路径`, `可借出数`, `被预订数`, `未上架数`, `已借出数`, `英文书名`, `出版年份`, `页数`)
VALUES
    ('从零搭建 C++ 程序', '孟知行', '9787000000018', '信息技术出版社', '计算机', '用小程序讲解变量、函数、类和文件读写。', NULL, 4, 0, 0, 0, 'Building C++ Programs from Scratch', 2024, 368),
    ('Qt 桌面应用练习册', '沈亦然', '9787000000025', '信息技术出版社', '计算机', '通过窗体、信号与槽和列表控件完成桌面程序练习。', NULL, 4, 0, 0, 0, 'Qt Desktop Applications Workbook', 2025, 284),
    ('MySQL 查询与建表入门', '乔云帆', '9787000000032', '信息技术出版社', '计算机', '介绍建表、关联查询、约束和事务的常见用法。', NULL, 4, 0, 0, 0, 'Getting Started with MySQL Queries and Tables', 2023, 312),
    ('每天读一点数据结构', '陆安辰', '9787000000049', '信息技术出版社', '计算机', '以图例和短习题讲解链表、栈、队列和树。', NULL, 4, 0, 0, 0, 'A Little Data Structures Every Day', 2022, 256),
    ('看得懂的计算机网络', '罗明远', '9787000000056', '信息技术出版社', '计算机', '从一次网页访问出发解释网络协议和数据传输。', NULL, 4, 0, 0, 0, 'Computer Networks Made Clear', 2021, 324),
    ('从需求到软件交付', '史宁川', '9787000000063', '信息技术出版社', '计算机', '用课程项目串起需求分析、设计、测试和交付。', NULL, 4, 0, 0, 0, 'From Requirements to Software Delivery', 2024, 298),
    ('编程调试小手册', '姚之恒', '9787000000070', '信息技术出版社', '计算机', '介绍断点、日志和复现问题的基本做法。', NULL, 4, 0, 0, 0, 'A Pocket Guide to Debugging', 2023, 176),
    ('数据库项目实训', '邹晓川', '9787000000087', '信息技术出版社', '计算机', '通过案例练习数据建模、索引和数据库接口。', NULL, 4, 0, 0, 0, 'Hands-On Database Projects', 2025, 352),
    ('河岸边的纸灯', '叶清许', '9787000000094', '青禾文艺出版社', '文学', '一部以旧渡口为背景的成长小说。', NULL, 4, 0, 0, 0, 'Paper Lanterns by the River', 2018, 224),
    ('春日来信集', '温书瑶', '9787000000100', '青禾文艺出版社', '文学', '以书信形式记录四座小城的春天。', NULL, 4, 0, 0, 0, 'Letters in Spring', 2020, 196),
    ('山村列车的终点', '柳向远', '9787000000117', '青禾文艺出版社', '文学', '讲述一条慢车线路与沿线居民的日常。', NULL, 4, 0, 0, 0, 'The Last Stop of the Village Train', 2017, 308),
    ('长街晚风', '祝清禾', '9787000000124', '青禾文艺出版社', '文学', '收录关于街巷、邻里和家常饭的短篇。', NULL, 4, 0, 0, 0, 'Evening Breeze on the Long Street', 2021, 268),
    ('没有邮戳的信', '简若衡', '9787000000131', '青禾文艺出版社', '文学', '主人公循着一封旧信寻找故人的故事。', NULL, 4, 0, 0, 0, 'Letters Without Postmarks', 2016, 212),
    ('夏末的纸船', '周思砚', '9787000000148', '青禾文艺出版社', '文学', '以童年记忆为主题的散文集。', NULL, 4, 0, 0, 0, 'Paper Boats at Summer’s End', 2022, 184),
    ('窗台上的小剧场', '舒雨眠', '9787000000155', '青禾文艺出版社', '文学', '适合校园演出的原创短剧选集。', NULL, 4, 0, 0, 0, 'A Little Theatre on the Windowsill', 2019, 232),
    ('远山微光', '顾时越', '9787000000162', '青禾文艺出版社', '文学', '一部围绕乡村教师与学生展开的小说。', NULL, 4, 0, 0, 0, 'A Glimmer in the Distant Mountains', 2023, 276),
    ('校园里的植物课', '傅青舟', '9787000000179', '星野科学出版社', '自然科学', '介绍校园常见植物的识别方法和观察记录。', NULL, 4, 0, 0, 0, 'Botany on Campus', 2020, 240),
    ('夜空观察二十讲', '黎星野', '9787000000186', '星野科学出版社', '自然科学', '介绍星座辨识、月相和简单的观测准备。', NULL, 4, 0, 0, 0, 'Twenty Lessons in Stargazing', 2024, 280),
    ('石头里的时间', '蓝景川', '9787000000193', '星野科学出版社', '自然科学', '通过常见岩石介绍地层和地表演变。', NULL, 4, 0, 0, 0, 'Time Written in Stone', 2019, 328),
    ('下雨之前', '苏云舒', '9787000000209', '星野科学出版社', '自然科学', '用日常例子解释云、降雨与天气变化。', NULL, 4, 0, 0, 0, 'Before the Rain', 2021, 192),
    ('候鸟经过这里', '阮知秋', '9787000000216', '星野科学出版社', '自然科学', '记录湿地常见候鸟的迁徙与栖息环境。', NULL, 4, 0, 0, 0, 'Where Migratory Birds Pass', 2022, 264),
    ('厨房里的物理实验', '孔溪明', '9787000000223', '星野科学出版社', '自然科学', '用厨房器具观察热传递、压强和浮力。', NULL, 4, 0, 0, 0, 'Physics Experiments in the Kitchen', 2023, 208),
    ('潮汐与海岸', '熊听澜', '9787000000230', '星野科学出版社', '自然科学', '介绍潮汐变化以及海岸生物的适应方式。', NULL, 4, 0, 0, 0, 'Tides and Coasts', 2018, 296),
    ('城市昆虫观察簿', '戴秋白', '9787000000247', '星野科学出版社', '自然科学', '提供常见昆虫的识别线索和户外观察建议。', NULL, 4, 0, 0, 0, 'A Field Notebook of Urban Insects', 2025, 248),
    ('馆藏地图里的旧城', '章明城', '9787000000254', '文史出版社', '历史', '以地图为线索介绍老城街区的变迁。', NULL, 4, 0, 0, 0, 'The Old City in Library Maps', 2017, 352),
    ('驿站与远行', '宋砚池', '9787000000261', '文史出版社', '历史', '讲述古代驿站、道路与往来通信。', NULL, 4, 0, 0, 0, 'Relay Stations and Distant Journeys', 2015, 304),
    ('古桥营造小史', '鲁扶桥', '9787000000278', '文史出版社', '历史', '介绍常见古桥的结构、工艺和地方故事。', NULL, 4, 0, 0, 0, 'A Short History of Ancient Bridge Building', 2020, 288),
    ('市井器物记', '方言之', '9787000000285', '文史出版社', '历史', '从日用器物观察不同时期的生活习惯。', NULL, 4, 0, 0, 0, 'Objects of Everyday City Life', 2019, 236),
    ('江南工坊档案', '白亦舟', '9787000000292', '文史出版社', '历史', '整理江南传统工坊中常见的手艺与流程。', NULL, 4, 0, 0, 0, 'Archives of Jiangnan Workshops', 2021, 384),
    ('从老照片读街区', '倪映川', '9787000000308', '文史出版社', '历史', '示范如何从照片中的建筑与招牌读出街区变化。', NULL, 4, 0, 0, 0, 'Reading Neighborhoods Through Old Photographs', 2024, 260),
    ('线条里的风景', '甘晚林', '9787000000315', '艺文出版社', '艺术', '用铅笔画练习构图、线条和明暗。', NULL, 4, 0, 0, 0, 'Landscapes in Lines', 2018, 168),
    ('写给新手的水彩课', '罗可心', '9787000000322', '艺文出版社', '艺术', '分步骤练习调色、铺色和表现光影。', NULL, 4, 0, 0, 0, 'Watercolor for Beginners', 2023, 192),
    ('走进手工书工作室', '马会宁', '9787000000339', '艺文出版社', '艺术', '介绍折页、缝装和封面设计的基础方法。', NULL, 4, 0, 0, 0, 'Inside a Bookbinding Studio', 2022, 216),
    ('电影镜头怎么讲故事', '席望舒', '9787000000346', '艺文出版社', '艺术', '以原创示例介绍景别、机位和剪辑节奏。', NULL, 4, 0, 0, 0, 'How Camera Shots Tell Stories', 2021, 304),
    ('博物馆里的色彩笔记', '章一棠', '9787000000353', '艺文出版社', '艺术', '从展品配色出发练习观察和记录。', NULL, 4, 0, 0, 0, 'Color Notes from the Museum', 2024, 208),
    ('听见一首歌的结构', '宋闻声', '9787000000360', '艺文出版社', '艺术', '通过节拍、旋律和段落理解基本曲式。', NULL, 4, 0, 0, 0, 'Hearing the Structure of a Song', 2020, 224),
    ('统计从身边开始', '郭亦诚', '9787000000377', '求知出版社', '数学', '从校园问卷讲解抽样、图表和基本统计量。', NULL, 4, 0, 0, 0, 'Statistics in Everyday Life', 2022, 296),
    ('给初学者的线性代数', '秦乐知', '9787000000384', '求知出版社', '数学', '用图形和小算例介绍向量与矩阵。', NULL, 4, 0, 0, 0, 'Linear Algebra for Beginners', 2023, 336),
    ('离散数学随堂练习', '邱启元', '9787000000391', '求知出版社', '数学', '围绕集合、逻辑和图论组织基础练习。', NULL, 4, 0, 0, 0, 'Classroom Exercises in Discrete Mathematics', 2024, 256),
    ('概率问题里的日常', '贺川宁', '9787000000407', '求知出版社', '数学', '用抽签、骰子和简单决策讲解概率。', NULL, 4, 0, 0, 0, 'Everyday Problems in Probability', 2021, 272),
    ('数学建模第一次', '段泽言', '9787000000414', '求知出版社', '数学', '示例展示从实际问题到模型验证的完整过程。', NULL, 4, 0, 0, 0, 'A First Course in Mathematical Modeling', 2025, 360),
    ('做一份读书笔记', '唐映禾', '9787000000421', '校园出版社', '学习方法', '介绍摘要、批注和阅读回顾的记录方法。', NULL, 4, 0, 0, 0, 'Keeping a Reading Journal', 2019, 160),
    ('把报告讲清楚', '陶言默', '9787000000438', '校园出版社', '学习方法', '通过实例练习报告结构、图表说明和口头表达。', NULL, 4, 0, 0, 0, 'Presenting Reports Clearly', 2023, 184),
    ('小组作业协作指南', '钟文和', '9787000000445', '校园出版社', '学习方法', '介绍任务分工、协作记录和进度沟通。', NULL, 4, 0, 0, 0, 'A Guide to Team Projects', 2022, 176),
    ('图书馆检索练习', '殷晓书', '9787000000452', '校园出版社', '学习方法', '通过示例练习书目、索引和关键词检索。', NULL, 4, 0, 0, 0, 'Library Search Exercises', 2024, 152),
    ('校园调查怎么做', '彭安雅', '9787000000469', '校园出版社', '学习方法', '用小型调查展示问卷设计、数据整理和呈现。', NULL, 4, 0, 0, 0, 'Conducting a Campus Survey', 2021, 216),
    ('一日三餐的整理术', '刘怀玉', '9787000000476', '生活出版社', '生活', '提供食材整理、备餐计划和简单的厨房记录方法。', NULL, 4, 0, 0, 0, 'Organizing Three Meals a Day', 2018, 192),
    ('阳台上的四季', '范青禾', '9787000000483', '生活出版社', '生活', '按季节介绍适合阳台种植的植物和养护方法。', NULL, 4, 0, 0, 0, 'Four Seasons on the Balcony', 2020, 228),
    ('周末步行地图', '龚云起', '9787000000490', '生活出版社', '生活', '用示例路线讲解城市步行与出行准备。', NULL, 4, 0, 0, 0, 'Weekend Walking Maps', 2023, 208),
    ('一张表安排一周', '伍心怡', '9787000000506', '生活出版社', '生活', '通过可复用的表格记录任务、时间和个人计划。', NULL, 4, 0, 0, 0, 'Planning a Week on One Sheet', 2025, 144);

INSERT INTO 实体书表 (书目ID,该书目第几本ID,唯一条形码,馆藏位置,状态)
SELECT b.书目ID,n.册序号,CONCAT(b.书目ID,'-',n.册序号),CONCAT('书架-',b.分类),'在架'
FROM 图书信息表 b CROSS JOIN (SELECT 1 AS 册序号 UNION ALL SELECT 2 UNION ALL SELECT 3 UNION ALL SELECT 4) n
WHERE b.书目ID BETWEEN 1 AND 50;
COMMIT;

-- 公告置顶与已读记录
CREATE TABLE 公告置顶锁 (编号 TINYINT PRIMARY KEY) ENGINE=InnoDB;
INSERT INTO 公告置顶锁 VALUES (1);
CREATE TABLE 公告阅读记录 (
  公告ID INT UNSIGNED NOT NULL,
  读者ID INT UNSIGNED NOT NULL,
  已读版本 BIGINT UNSIGNED NOT NULL,
  PRIMARY KEY (公告ID,读者ID),
  FOREIGN KEY (公告ID) REFERENCES 公告信息表(公告ID) ON DELETE CASCADE
) ENGINE=InnoDB;
ALTER TABLE `公告信息表`
  ADD COLUMN `置顶开始时间` DATETIME NULL,
  ADD COLUMN `置顶结束时间` DATETIME NULL,
  ADD COLUMN `发布部门` VARCHAR(120) NOT NULL DEFAULT '',
  ADD COLUMN `附件链接` TEXT NULL,
  ADD COLUMN `公告版本` BIGINT UNSIGNED NOT NULL DEFAULT 1,
  ADD CONSTRAINT chk_notice_period CHECK (
    (`置顶开始时间` IS NULL AND `置顶结束时间` IS NULL) OR
    (`置顶开始时间` IS NOT NULL AND `置顶结束时间` IS NOT NULL AND `置顶开始时间` < `置顶结束时间`));

SELECT (SELECT COUNT(*) FROM information_schema.tables WHERE table_schema=DATABASE()) AS 表数,
       (SELECT COUNT(*) FROM 管理员信息表) AS 管理员,
       (SELECT COUNT(*) FROM 读者信息表) AS 读者,
       (SELECT COUNT(*) FROM 图书信息表 WHERE 英文书名 IS NOT NULL AND ISBN IS NOT NULL AND 出版年份 IS NOT NULL AND 页数 IS NOT NULL) AS 资料完整书目,
       (SELECT COUNT(*) FROM 实体书表 WHERE 状态='在架') AS 在架册数;

