# Pizza Ordering System

SOE103 五人小组 C11 项目。仓库：<https://github.com/XiaoruChang/pizza_order>。
五个成员 PR 已合入 main；已补齐共享存储、正式订单、充值、历史、输入和全部业务接入。

## 构建与运行

需要 CMake 3.20+ 和 C11 编译器。Windows MinGW：

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
ctest --test-dir build --output-on-failure
.\build\pizza_order.exe
```

Windows 使用系统 BCrypt；其他平台需要 OpenSSL 开发库，CMake 链接 OpenSSL::Crypto。
MSVC 可使用默认生成器，并在构建和测试时指定配置。非 Windows 平台本次尚未实测。

默认数据文件为当前工作目录的 `pizza.pizza`，也可指定：

```powershell
.\build\pizza_order.exe .\my-shop.pizza
```

首次运行设置经理用户名及8～64字节密码，没有默认密码。真实控制台输入密码时隐藏回显。
经理登录后选择菜单管理，分别添加饼底、尺寸、口味。初始菜单为空。
客户注册成功后保存显示的账户编号，以编号和密码登录，充值后可点餐、查看余额与历史、修改资料。
历史订单时间以运行电脑的本地日期时间显示，格式为 `YYYY-MM-DD HH:MM:SS`；数据文件仍保存 UTC Unix 秒。
经理可增改、停用/恢复客户，维护菜单及价格，并查看销售统计。
退出后重新打开同一个文件即可恢复数据。损坏数据会报错并保留，程序不会自动覆盖重建。
同一数据文件仅允许一个进程和一个状态句柄访问，调用串行执行。

## 接口与实现

所有业务使用 `include/` 的公共类型和签名，金额为整数分。
公开接口、权限、所有权和事务约定见 [public-api.md](docs/public-api.md)。
`AppState` 的唯一正式定义在 `src/state_private.h`，其他模块不复制私有状态结构。
账户、菜单、充值、订单修改在返回成功前保存；订单、扣款和下一订单号一次提交，失败保留原状态。
历史保存成交名称与价格，改价和下架不修改旧订单；销售统计按口味ID合并，使用已乘数量的成交小计。

| 路径 | 内容 |
| --- | --- |
| `src/account.c`, `src/credential.c` | 账户、认证、随机盐与PBKDF2密码验证 |
| `src/menu.c`, `src/pricing.c` | 菜单管理和计价 |
| `src/order.c`, `src/wallet*.c` | 正式订单、历史、销售快照、余额与充值 |
| `src/storage.c`, `src/state_private.h` | 统一状态、版本化文件和原子提交 |
| `src/input.c`, `src/adapters.c`, `src/main.c` | 严格输入、全部业务回调及正式入口 |
| `src/app.c`, `src/sales.c` | 客户/经理菜单和只读销售统计 |
| `tests/` | 原模块测试、真实业务及可执行程序重启测试 |

`pizza_demo` 保留固定内存销售示例，路径为经理入口2→统计3，显示2单、5个披萨、151.50；演示登录无真实认证。
`examples/order_demo.c` 的CSV收据演示仍独立保留，不是正式数据文件格式。

## 检查与协作

根目录CTest包含全部12项测试。公共接口另按以下命令检查：

```powershell
cmake -S contracts -B build/contracts -G "MinGW Makefiles"
cmake --build build/contracts
```

整合说明、实际验证范围及限制见 [local-integration.md](docs/local-integration.md)。
成员回调约定见 [integration.md](docs/integration.md)，协作流程见 [teamwork.md](docs/teamwork.md)。
原 `part*-report` 和 `docs/testing/` 保留历史记录及受测提交，不代表当前实现状态。
构建产物、密码、运行数据和本地配置不提交Git。
