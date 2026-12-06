# Pizza Ordering System

SOE103 五人小组 C11 项目。仓库地址：<https://github.com/XiaoruChang/pizza_order>。

## 从这里开始

1. 所有人直接使用 `include/` 中同一版本的公共头文件，不自行重复定义公共结构或更改函数签名。
2. 阅读 [公共接口清单](docs/public-api.md)，确认分工、金额、权限、错误码、保存和内存所有权约定。
3. 使用 [组员开发提示词](docs/teamwork.md)，填写个人分支、本地目录、任务和验收标准后交给自己的编程助手执行。
4. 在 `dev/<姓名或用户名>` 开发并提交到 `main` 的 PR，默认由组长审查和合并。

## 当前 main 的范围

当前发布的是公共接口基线：12 个公共头文件、接口规则、协作说明和独立编译检查。
`src/result.c` 已实现错误码说明函数；五个成员 PR 提供账户业务、菜单管理与计价、
独立点餐流程、余额查询/检查/纯扣款计算，以及销售统计和客户/经理菜单框架。
正式存储、充值、订单/历史公共接口及 AppServices 适配仍待完成，不能将模块测试通过视为完整业务验收。

成员 2 的实现范围见[菜单与价格开发说明](docs/part2-menu-pricing.md)；
成员 4 的实现范围见[余额与历史开发说明](docs/part4-wallet-history.md)。

`AppState` 暂为不透明类型。负责公共存储与整合的成员需先与账户、订单、余额成员
统一私有状态结构和事务辅助接口，其他成员不能各自定义不同的 `struct AppState`。
相关业务实现通过后续成员 PR 合入。

## 分工与文件

| 分工 | 公共接口 |
| --- | --- |
| 成员 1：账户 | `account.h` |
| 成员 2：菜单和价格 | `menu.h`、`pricing.h` |
| 成员 3：订单 | `order.h` |
| 成员 4：余额和历史 | `wallet.h`、`history.h` |
| 成员 5：统计和整合 | `app.h`、`sales.h`、公共存储和输入 |
| 全组共享 | `models.h`、`result.h`、`storage.h`、`input.h` |

## 检查公共接口

需要 CMake 3.20+ 和 C11 编译器。Windows MinGW 示例，在仓库根目录执行：

```powershell
cmake -S contracts -B build/contracts -G "MinGW Makefiles"
cmake --build build/contracts
```

Linux/macOS 或 MSVC 可省略生成器参数，并使用相应工具链。
此检查会逐个重复包含 12 个头文件，并以两种顺序组合包含全部头文件，
同时构建错误码说明静态库。开启严格编译警告并视为错误。
它验证公共声明可编译，尚不包含业务运行测试。

后续若根目录已有完整系统的 `CMakeLists.txt`，还需按该实现的说明构建系统并运行测试；
添加自己的源文件时同步维护对应构建目标。

## 主要业务约定

- 金额使用整数分，成功的业务修改在返回前保存。
- 客户只能操作本人账户与订单；经理修改操作要求经理会话。
- 订单与扣款由订单模块统一提交；充值与结算不能各自保存一半状态。
- 历史订单保存成交时的名称和价格；统计使用历史实收小计。
- 公共函数声明、类型或业务含义需要变更时，先说明对其他成员的影响并协调。
- 不提交密码、密钥、本地配置、运行数据和构建产物。

## 构建和运行

需要 CMake 3.20+ 和 C11 编译器。Windows MinGW 示例：

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
.\build\pizza_order.exe
.\build\pizza_demo.exe
```

Linux/macOS 可省略 `-G "MinGW Makefiles"`，运行 `./build/pizza_order` 或 `./build/pizza_demo`。
MSVC 可使用默认生成器，运行 `ctest --test-dir build -C Debug --output-on-failure`。
构建产物不提交 Git；最终作业的可执行文件由组长在验收后打包。

演示路径：选择 `2` 进入演示经理菜单，再选择 `3` 查看固定样例；`0` 返回，`0` 退出。
预期为 2 笔已支付订单、5 个披萨、销售额 151.50；未支付、取消和退款订单不计入。
演示客户入口为 `1`，使用演示账户 1001；客户业务操作仍显示未接入。
演示不需要用户名或密码，不能作为真实身份认证使用。

## 目录和成员接入

| 路径 | 用途 |
| --- | --- |
| `include/sales.h`, `src/sales.c` | 只读销售快照、统计和报表输出 |
| `include/app.h`, `src/app.c` | 登录入口、客户/经理菜单和功能分发 |
| `src/main.c` | 正式入口，等待绑定成员模块 |
| `examples/demo.c` | 独立演示接入和固定内存样例 |
| `tests/` | 统计、菜单集成和可执行程序冒烟测试 |
| `docs/integration.md` | 回调约定、统计口径和待联调事项 |
| `docs/part5-report.md` | 第五部分需求分析、设计和测试记录 |

其他成员可保留自己的账户、订单和存储结构，通过 `AppServices` 适配器接入。
这里新增的接口仅服务于第五部分，没有修改其他成员已有接口（初始仓库不存在这些接口）。
接入前由小组确认 `docs/integration.md` 中的映射，避免各模块重复实现扣款或订单保存。

## 检查

所有目标开启严格编译警告并视为错误。`ctest` 覆盖统计口径、金额/数量溢出、异常快照、
角色隔离、功能分发、登录失败、输入校验、快照释放，以及两个可执行程序的实际运行。
实际执行结果和剩余验收阻塞见 `docs/part5-report.md`。
## 账户模块状态

账户业务逻辑已经按 `include/account.h` 和 `docs/public-api.md` 实现，使用
`src/account_private.h` 与存储层协作。当前仓库还没有 `AppState`/`storage_*` 的正式实现，
因此测试使用独立后端验证账户行为；存储成员接入时需要实现同一私有接口并补充关闭后重开的持久化测试。
