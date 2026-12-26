# 🐾 流浪猫投喂点位记录系统

> 为城市流浪猫救助志愿者打造的轻量级桌面管理工具 · C++ 面向对象课程设计

---

## 一、系统简介

「流浪猫投喂点位记录系统」面向校园/社区流浪猫救助志愿者，解决**投喂点位分散、猫咪档案缺失、投喂记录不完整、低库存无人补粮**等痛点。系统覆盖「**发现猫咪 → 建档 → 设点位 → 日常投喂 → 智能提醒 → 数据统计**」完整闭环。

**设计理念**：配色采用**奶油米白 + 深咖 + 珊瑚粉 + 柔金**的高级暖色系，侧边栏导航、卡片式布局，传递温暖、可信赖的救助氛围。

---

## 二、系统功能

| 模块 | 功能说明 |
|---|---|
| 🏠 **爱心仪表盘** | 实时统计：在册猫咪数、已绝育数、点位数、需补粮数、累计投喂次数/克数、今日投喂、最活跃志愿者 |
| 📍 **投喂点位管理** | 新增/编辑/删除投喂点位；记录位置、猫粮类型、存量、容量、建议投喂间隔、风险等级、负责志愿者 |
| 🐱 **猫咪档案** | 为每只流浪猫建立档案：昵称、毛色、性别、健康状态、是否绝育、发现地点、备注 |
| 📖 **投喂打卡** | 双击点位列表或点「去投喂」，录入克数、投喂人、见到的猫、备注；自动扣减库存并写流水 |
| 🔔 **智能提醒中心** | 自动检测：①库存 ≤20% 提醒补粮；②超过建议投喂间隔提醒巡点 |
| ℹ️ **关于** | 版本信息与设计说明 |

---

## 三、技术亮点（对应考核点）

| 考核点 | 实现方式 |
|---|---|
| 5 个以上职责清晰的类 | `Entity`(抽象基类)、`Cat`、`FeedingPoint`、`FeedingRecord`、`Repository<T>`(泛型仓储)、`CsvStore`(持久化)、`StatisticsService`、`NotificationEngine`、`AppController`、`MainWindow` 共 10 个类 |
| 继承与多态 | `Cat` / `FeedingPoint` / `FeedingRecord` 均继承抽象基类 `Entity`，多态实现 `toFields()` / `fromFields()` / `displayName()` |
| 文件流持久化 | `CsvStore` 用 `std::ofstream`/`std::ifstream` 把数据写入 `data/*.csv`，关闭后不丢失 |
| 异常处理 | `AppException` 基类 + `InvalidInputException`(非法输入) / `FileException`(文件错误) / `OutOfRangeException`(越界)；启动加载失败弹窗提示而不崩溃 |
| 真正的图形界面 | Win32 原生 API（窗口、按钮、列表框、组合框、模态对话框、状态栏、自绘导航按钮），非控制台 |
| Git 管理 | 详见提交历史 |

---

## 四、目录结构

```
liulangmao/
├── include/               # 头文件（类声明）
│   ├── Entity.h           # 抽象基类
│   ├── Cat.h              # 猫咪实体
│   ├── FeedingPoint.h     # 投喂点位实体
│   ├── FeedingRecord.h    # 投喂流水实体
│   ├── Repository.h       # 泛型仓储（增删改查）
│   ├── CsvStore.h         # CSV 文件持久化
│   ├── Exceptions.h       # 异常体系
│   ├── StatisticsService.h# 统计服务
│   ├── NotificationEngine.h# 智能提醒引擎
│   ├── AppController.h    # 应用门面
│   └── MainWindow.h       # Win32 主窗口
├── src/                   # 实现文件
│   ├── main.cpp           # 程序入口
│   ├── Entity.cpp
│   ├── Cat.cpp
│   ├── FeedingPoint.cpp
│   ├── FeedingRecord.cpp
│   ├── AppController.cpp
│   ├── StatisticsService.cpp
│   ├── NotificationEngine.cpp
│   └── MainWindow.cpp
├── data/                  # 运行时自动生成（cats.csv / points.csv / records.csv）
├── bin/                   # 编译输出目录
├── build.bat              # MinGW 一键编译脚本
├── StrayCatFeeding.vcxproj# Visual Studio 工程文件
└── README.md
```

---

## 五、编译与运行

### 方式 A：MinGW-w64（推荐）

1. 安装 [MinGW-w64](https://www.mingw-w64.org/) 或 [WinLibs](https://github.com/brechtsanders/winlibs_mingw/releases)，确保 `g++` 在 PATH 中。
2. 双击 `build.bat`，或在 PowerShell 中执行：
   ```powershell
   .\build.bat
   ```
3. 编译成功后运行：
   ```powershell
   .\bin\StrayCatFeeding.exe
   ```

### 方式 B：Visual Studio 2022

1. 用 Visual Studio 打开 `StrayCatFeeding.vcxproj`。
2. 选择 **Release | x64**，按 `Ctrl + F5` 编译运行。

> 首次运行会在 `data/` 目录自动生成演示数据（3 只猫、3 个点位、2 条投喂记录），方便快速体验。

---

## 六、操作说明（交互指南）

| 操作 | 说明 |
|---|---|
| **左侧导航栏** | 点击切换 6 个页面：仪表盘 / 投喂点位 / 猫咪档案 / 投喂记录 / 提醒中心 / 关于 |
| **新增点位** | 进入「投喂点位」页 → 右上角点「新增」→ 在弹窗中填写名称、位置、存量、容量、间隔、风险等级 → 确定 |
| **新增猫咪** | 进入「猫咪档案」页 → 点「新增」→ 填写昵称、毛色、性别、健康状态、是否绝育 → 确定 |
| **去投喂** | 在「投喂点位」列表中选中一行 → 点「去投喂」（或**直接双击该行**）→ 填写克数、投喂人 → 确定；系统自动扣减库存并生成流水 |
| **删除** | 选中一行 → 点「删除」→ 确认（删除点位会级联删除其全部投喂流水） |
| **查看提醒** | 进入「提醒中心」页，系统自动列出低库存与超期未投喂的点位 |
| **退出保存** | 直接关闭窗口，所有变更自动写入 `data/*.csv` |

---

## 七、设计文档（类图简述）

```
            ┌─────────────┐
            │   Entity     │  ← 抽象基类（虚函数契约）
            │ + toFields() │
            │ + fromFields()│
            │ + displayName()│
            └──────┬──────┘
       ┌──────────┼─────────────┐
       │          │             │
   ┌───┴───┐ ┌────┴────┐ ┌─────┴──────┐
   │  Cat  │ │FeedingPoint│ │FeedingRecord│
   └───────┘ └─────────┘ └────────────┘

Repository<Cat>  Repository<FeedingPoint>  Repository<FeedingRecord>
       ↑                ↑                      ↑
       └──────── AppController（门面，持有三大仓储）────────┘
                        ↓
              StatisticsService / NotificationEngine
                        ↓
                   MainWindow（Win32 GUI）
```

---

## 八、个人信息

| 项目 | 内容 |
|---|---|
| 课程 | C++ 面向对象程序设计 大作业 |
| 题目 | 流浪猫投喂点位记录系统 |
| 开发工具 | Visual Studio 2022 / MinGW-w64 (GCC 14) |
| 平台 | Windows 10/11 |
| 许可证 | 仅用于课程学习与答辩展示 |

---

> 💖 **每一次投喂，都是给流浪生命的一束光。**
