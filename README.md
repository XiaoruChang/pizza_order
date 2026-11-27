# pizza_order

## 点餐与下单

顾客登录后可选择披萨类型、尺寸、配料和数量。每单最多添加 20 个条目，每个条目的数量为 1 至 99。确认前会显示各条目的单价和订单总价。输入 `0` 可以取消，输入结束同样会取消。金额统一用整数分计算。

### 在 VS Code 中运行点餐演示

在项目根目录的 PowerShell 终端编译并运行。

```powershell
$demoExe = Join-Path $env:TEMP 'pizza-order-demo.exe'
$receipt = Join-Path $env:TEMP ('pizza-receipt-' + [guid]::NewGuid().ToString('N') + '.csv')
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Isrc src/order.c examples/order_demo.c -o $demoExe
if ($LASTEXITCODE -eq 0) { & $demoExe $receipt }
```

可依次输入 `1`、`2`、`3`、`2`、`2`、`1`，每次按回车。这会选两份 12 英寸玛格丽特薄底披萨，总价为 58.00。确认后用 `Get-Content -LiteralPath $receipt` 查看订单明细。

演示每次运行以 100.00 的示例余额开始，成功结算时把一笔订单和结算后的余额写入新的收据文件。每次运行请使用新的收据路径。正式顾客账户和订单历史通过下述接口接入。

| 饼底 | 基础价 |
| --- | ---: |
| 1. 薄脆饼底 | 20.00 |
| 2. 手抛饼底 | 25.00 |
| 3. 铁盘厚底 | 28.00 |
| 4. 全麦饼底 | 27.00 |
| 5. 芝士夹心饼底 | 32.00 |

| 配料 | 加价 |
| --- | ---: |
| 1. 至尊 | 8.00 |
| 2. 夏威夷 | 6.00 |
| 3. 玛格丽特 | 4.00 |
| 4. 烧烤鸡肉 | 7.00 |
| 5. 意式辣肠 | 7.00 |
| 6. 蘑菇菠菜 | 5.00 |
| 7. 四重芝士 | 9.00 |

输入字母、小数、带符号数字、超出范围的号码或超长内容时，程序会提示当前允许的范围并让顾客重输。只有在确认提示处输入有效的 `1` 才会尝试结算。

### 模块接入

顾客菜单调用 `order_run(stdin, stdout, account_id, &services)`。`OrderServices` 需要提供下单期间有效的菜单选项和两个回调。

- `quote` 通过菜单模块查询组合与单价。组合不可用时，顾客可以重新选择。
- `checkout` 接收顾客编号、商品编号、数量、已确认单价和订单总额。正式接入时，回调须重新核对报价、检查余额，并在同一个事务中扣款和保存订单。成功时返回已保存的订单编号。余额不足、价格变化或保存失败时，应保留原余额且不产生订单。回调如需保留订单数据，应在返回前复制。

当前仓库还没有正式菜单、登录、余额和订单存储实现。测试使用内存替身验证下单流程和回调行为，正式接入后需用实际存储重复验证结算和订单历史。

### 在 VS Code 中运行测试

在仓库根目录打开 PowerShell 终端。以下命令把测试程序编译到系统临时目录。

```powershell
$orderTest = Join-Path $env:TEMP "pizza-order-tests.exe"
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Isrc src/order.c tests/test_order.c -o $orderTest
if ($LASTEXITCODE -eq 0) { & $orderTest }
```

预期显示 `All 7 order test groups passed.`。测试覆盖多种商品合计、各环节的错误输入与重试、主动取消和输入结束、余额不足、价格变化、保存失败、金额溢出、空菜单及购物车上限。
