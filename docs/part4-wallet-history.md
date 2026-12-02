# 第四部分：余额与订单历史

## 当前交付状态

本次只实现现有公共接口允许独立完成的三个函数。第四部分尚未全部完成，
充值、历史查询和持久化联调需要成员 1/3/5 的实现及统一私有接口；
本分支在依赖补齐前应作为 Draft PR 审查。

未更改 `include/` 中任何公共类型、签名、金额单位或错误码。
未定义 `struct AppState`，也未添加假成功的存储、充值或订单实现。

## 需求分析与程序设计

金额为 `Money`（`int64_t`），单位为分。业务函数不读取键盘、不打印菜单。

| 要求 | 本次实现与依赖 |
| --- | --- |
| 查询余额 | `wallet_get_balance` 只接受非零客户编号的客户会话；通过 `account_get_customer` 每次读取本人资料，重新检查启用状态，再返回余额副本 |
| 检查余额 | `wallet_check_funds` 接受非负金额，读取当前余额并复用扣款计算；不扣款、不预留余额 |
| 扣款计算 | `wallet_calculate_debit` 是纯函数，先检查参数、非负金额和足额条件，再计算余额减金额；不访问状态、不写文件 |
| 充值 | 待实现 `wallet_deposit`：必须使用成员 5 的候选状态与原子提交机制，成功前完成持久化，拒绝非正金额及加法溢出 |
| 个人历史 | 待实现 `history_list_orders`：需要订单只读枚举机制，按当前会话筛选并按订单号降序复制，遵守公共列表容量约定；详情交由 `order_get` |

三个已实现函数均在验证成功后才写输出，错误不会覆盖调用者原有输出。
余额读取遇到非法负余额返回 `RESULT_INVALID_DATA`；账户接口返回的错误原样传播。
有效扣款满足 `0 <= amount <= balance <= INT64_MAX`，因此差值不会溢出。
零元订单和余额为零的零元检查均允许。

代码位置：

- `src/wallet.c`：余额读取和余额检查；最终程序链接时需要真实 `account_get_customer`。
- `src/wallet_calculate_debit.c`：单独翻译单元，订单模块可单独链接纯计算，避免引入账户依赖。
- `modules/wallet/CMakeLists.txt`：仅构建本模块的静态库与单元测试，不替代现有 `contracts/` 或未来的系统构建入口。

余额检查只是当下的只读结果。正式下单必须由 `order_submit` 在统一候选状态里
重验余额、调用纯扣款计算，并一次保存订单、余额和下个订单号。
不得在余额模块新增单独保存扣款的公共写接口。

## 构建与测试

在仓库根目录执行，要求 CMake 3.20+ 和 C11 编译器：

```powershell
cmake -S contracts -B build/contracts
cmake --build build/contracts --config Debug
cmake -S modules/wallet -B build/wallet
cmake --build build/wallet --config Debug
ctest --test-dir build/wallet -C Debug --output-on-failure
```

MinGW 可在两条配置命令中添加 `-G "MinGW Makefiles"`。
Visual Studio 多配置生成器使用上述 `--config Debug` 和 `-C Debug`。
本机 CMake 未加入 PATH，实际使用 Visual Studio 安装目录下的 `cmake.exe`、
`ctest.exe`，生成器为 `Visual Studio 18 2026`，平台为 x64。

实际结果（2026-12-02）：

| 检查 | 结果与范围 |
| --- | --- |
| 公共接口配置与构建 | 通过；12 个头文件重复/组合包含及 `result.c` 静态库，MSVC `/W4 /WX` |
| 余额模块配置与构建 | 通过；C11，MSVC 19.51，`/W4 /WX` |
| `wallet_debit` | 通过；15 组金额边界及空输出参数，包括零、恰好足额、不足、负数、`INT64_MIN/MAX`；失败输出不变；无需账户/存储也可链接 |
| `wallet_reads` | 通过；非法参数、客户/经理/未登录会话、零账户号、本人编号转发、即时停用、零余额、最大余额、负余额和账户依赖错误传播；失败输出不变 |

`wallet_reads` 使用明确的账户接口替身和从不解引用的身份令牌，不定义私有状态布局。
这些是模块单元测试，不能证明真实登录、持久化、充值、订单历史或全系统流程完成。

## 必须协调与补齐的内容

已检查主仓库 `main`、`dev/XiaoruChang` 及全部现有 PR（2026-12-02）：

- [PR #2：账户模块](https://github.com/XiaoruChang/pizza_order/pull/2)，
  来源 `FrankDebruyne508/pizza_order` 的 `dev/Jiabao.Gao25`，受查提交
  `64483410206fb4b0a84fbb1f4939c7ed9d15f2b8`。
  `src/account_private.h` 定义 `AccountStore` 和 `account_backend_read/clone/commit/dispose`，
  但正式后端没有实现，文档明确要求存储成员接入；不能将测试后端当成真实持久化。
- [PR #3：下单模块](https://github.com/XiaoruChang/pizza_order/pull/3)，
  来源 `2351475383-ux/pizza_order` 的 `dev/Ziang.Yin`，受查提交
  `466c4bda0d6b573bc80e9d95aa23eb819910e914`。
  这是使用 `OrderFlowServices` 回调的独立流程；PR 仍为 Draft，
  明确列出共享事务与正式余额、历史适配待联调，没有历史订单枚举后端。
- `dev/XiaoruChang` 的 `docs/integration.md` 说明菜单适配与销售快照口径，
  没有定义 `AppState`、完整状态提交或客户历史存储接口。

上述未合并 PR 中的接口可作为成员协调的依据，不能推定已经完成真实存储集成。

1. 成员 5 与成员 1/3/4 提供同一套私有状态与事务约定：如何读取当前客户、
   构建候选状态、在候选中调整余额、提交与释放；保存失败时必须保留原内存与原文件。
2. 成员 3/5 提供只读订单遍历或按客户查询的内部接口。不能使用经理销售快照冒充客户历史，
   也不能通过猜测订单号逐个调用 `order_get` 来发现历史。
3. 接入真实账户、存储和订单实现后，补充充值正数/零/负数/溢出、写入及替换失败、
   历史空列表/容量不足/排序/跨客户隔离/成交快照、停用账户和关闭重开一致性测试。
4. 成员 5 的 `AppServices` 适配层接入余额、充值和历史；适配器应保留真实会话，
   复用统一输入解析和错误映射。

收到上述既定接口或实现分支后继续开发，不自行创造另一套 `AppState` 或存储格式。
