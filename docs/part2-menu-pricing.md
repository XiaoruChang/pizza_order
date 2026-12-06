# 第二部分：披萨菜单与价格

## 当前交付状态

本分支实现 `include/menu.h` 的全部 5 个公共函数与 `include/pricing.h` 的
`pricing_quote`，对应分工第 2 部分：披萨类型、尺寸和配料的管理，经理菜单与价格维护，
以及按配置计算费用。

未更改 `include/` 中任何公共类型、函数签名、金额单位或错误码。
未定义 `struct AppState`：菜单数据通过 `src/menu_private.h` 的 `MenuStore` 与四个
`menu_backend_*` 接缝交给成员 5 的存储实现，沿用 PR #2 账户模块
`src/account_private.h` 相同的接缝命名和所有权规则，不另造第二套内部状态。

正式存储、`AppServices` 适配层和整机联调尚未入库，因此本 PR 作为 Draft 供组长审查，
不表示完整系统验收。无关联 Issue。

## 需求分析与程序设计

| 公共函数 | 行为与规则 |
| --- | --- |
| `menu_get` | 所有用户可读，包括已下架选项（供检查与历史引用）；编号 0 返回 `INVALID_INPUT`，不存在返回 `NOT_FOUND`，返回独立值副本 |
| `menu_list` | 按 `MENU_CRUST/SIZE/TOPPING` 过滤，可选包含下架选项；先以 `NULL/0` 查询条数，再复制记录；容量不足返回 `BUFFER_TOO_SMALL` 且不写部分记录；结果按 `option_id` 升序 |
| `menu_get_revision` | 返回当前菜单版本；版本为 0 属损坏数据，返回 `INVALID_DATA` |
| `menu_add` | 仅经理；校验类别、名称和价格；分配跨三个类别全局唯一、非零、递增且不复用的编号；默认上架；成功后版本 +1，并把新编号写入输出 |
| `menu_update` | 仅经理；只修改名称和价格，编号与类别不变；值与原来相同也算一次成功写入，版本 +1 |
| `menu_set_available` | 仅经理；上架/下架，保留编号与历史关联，历史订单不受影响；两个方向都版本 +1 |
| `pricing_quote` | 所有用户可读的纯查询：校验三个编号非零、类别匹配、全部上架、数量 1～99；`单价 = 饼底 + 尺寸 + 口味`，`小计 = 单价 × 数量`；每一步加法与乘法检查 `int64_t` 溢出；返回当前菜单版本；不扣款、不写文件、不打印 |

公共规则（与 `docs/public-api.md` 一致）：

- 金额为整数分 `int64_t`，价格非负；名称最多 63 字节 UTF-8，非空、不含控制字符。
- 菜单编号跨饼底、尺寸、口味三个类别全局唯一，停用后不复用；编号计数器递增会溢出时返回
  `RESULT_OVERFLOW`。
- 每次成功的菜单写操作都递增持久化版本，即使写入值与原值相同；版本本身为
  `UINT64_MAX` 时整次操作失败且不改变任何状态——订单结算依赖该版本判断报价是否过期。
- 所有失败不修改输出参数和系统状态：写操作先深克隆候选 `MenuStore`，校验并修改候选，
  再交给 `menu_backend_commit` 一次提交；提交失败返回存储错误，旧内存状态和旧文件都保留。
- 列表接口遵守统一的 `out_items + capacity + out_count` 约定；顺序错误、容量不足和非法参数
  分别使用 `INVALID_INPUT`、`BUFFER_TOO_SMALL`、`INVALID_ARGUMENT`。
- 菜单写入成功前必须完成持久化，由成员 5 的 `menu_backend_commit` 负责；本模块不提供
  单独的保存入口，也不写占位成功实现。

文件位置：

- `src/menu.c`：菜单读取、经理写操作、候选克隆与提交编排。
- `src/pricing.c`：只调用公共读取接口完成计价，不依赖私有状态布局。
- `src/menu_private.h`：`MenuStore` 与 `menu_backend_read/clone/commit/dispose`
  四个接缝声明，由存储实现；测试提供替身。
- `modules/menu/CMakeLists.txt`：仅构建本模块静态库与两个单元测试，不替代 `contracts/`
  检查或未来整机构建入口。
- `tests/menu/`：测试专用 `AppState` 与后端实现、菜单测试和计价测试。

与现有 `AppServices` 的对接（由成员 5 适配层完成，本次不改回调签名）：

- `manage_menu` → `menu_list`、`menu_get`、`menu_add`、`menu_update`、
  `menu_set_available`，价格管理包含在菜单编辑中。
- `place_order` → 用 `menu_list` 构造草稿，再通过 `pricing_quote`（或订单模块的
  `order_quote`）计费并展示确认。

## 构建与测试

环境：Windows 11 26200（中文）、MinGW-w64 GCC 8.1.0、GNU Make 4.2.1、
CMake 4.5.1、C11，公共检查与模块均开启 `-Wall -Wextra -Wpedantic -Werror`
（MSVC 分支为 `/W4 /WX` 但本机未安装 MSVC，未实测）。

```powershell
cmake -S contracts -B build/contracts -G "MinGW Makefiles"
cmake --build build/contracts
cmake -S modules/menu -B build/menu -G "MinGW Makefiles"
cmake --build build/menu
ctest --test-dir build/menu --output-on-failure
```

实际结果（2026-12-06）：

| 检查 | 结果与范围 |
| --- | --- |
| 公共接口配置与构建 | 通过；12 个头文件逐个重复包含与两种顺序组合，外加 `result.c` 静态库 |
| 菜单模块配置与构建 | 通过；C11，两个源文件与测试目标在严格警告下无警告 |
| `menu_api` | 通过；参数与权限、编号与版本递增、提交失败不落地、编号/版本溢出、损坏计数器、列表排序与容量约定、独立副本 |
| `menu_pricing` | 通过；类别/上架/数量校验、整数分计价、加法与乘法溢出、损坏价格与版本、失败输出不变、查询不修改状态 |

说明：本机仓库路径含中文字符，MinGW 8.1 的 `make` 无法在该路径下派生子进程（ANSI
编码问题，与代码无关）。上述 CMake 命令在 ASCII 路径下的同一工作树副本执行；同时在
原仓库路径直接用 GCC 严格警告编译并运行两个测试也通过，源码本身不依赖路径。
`git diff --check` 通过，未提交构建产物或本地配置。

未验证：真实文件持久化、关闭后重开一致性、写入/替换失败回滚（依赖成员 5 存储实现）；
MSVC/其他平台构建；整机端到端报价→下单流程。

## 必须协调与补齐的内容

已检查 `main`、`dev/XiaoruChang` 与全部现有 PR（2026-12-06）：

- PR #1（组长）是自定义回调架构下的销售统计与客户/经理菜单框架，基于初始提交，与
  `docs/public-api.md` 的公共接口基线不同源，仍为 Draft。
- PR #2（账户，`FrankDebruyne508` / `dev/Jiabao.Gao25`）定义 `AccountStore` 和
  `account_backend_read/clone/commit/dispose`，正式后端未实现、测试用替身；本模块沿用该接缝模式。
- PR #3（下单，`2351475383-ux` / `dev/Ziang.Yin`）是独立的 `OrderFlowServices` 流程，
  Draft，未改公共头文件，明确待共享事务与余额/历史适配。
- PR #4（余额，`Stevejob23` / `dev/Ziheng.Ma`）实现余额读取、检查和纯扣款计算，
  其余待共享事务，Draft。

`main` 尚无 `AppState` 定义、`storage_*` 实现或其他人的菜单实现可复用。需要：

1. 成员 5 与成员 1/3/4 统一私有状态：`AppState` 同时容纳 `AccountStore`、`MenuStore`
   及订单/余额数据，实现 `menu_backend_*` 四个函数；`menu_backend_commit` 必须在同一事务里
   序列化整份状态并原子替换文件，失败保留旧内存与旧文件。
2. 菜单版本 `revision` 纳入订单结算：`order_quote` 与 `order_submit` 需比较报价版本与
   当前版本（不一致返回 `QUOTE_CHANGED`），并检查选项关停（`OPTION_UNAVAILABLE`）。
3. 成员 5 适配层绑定 `manage_menu`，复用 `input.h` 解析输入，不新增公共接口。
4. 存储接入后补充：真实持久化与重启一致性、写入/替换失败回滚、下架/改名后历史订单不变、
   报价→下单整机联调，以及 MSVC 与 Linux 构建验证。
