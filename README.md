# pizza_order

## Customer ordering and checkout

The ordering module lets a customer select a pizza crust, size, topping, and quantity. Each order supports up to 20 items, with 1 to 99 pizzas per item. The customer sees the unit price and subtotal for each line, followed by the order total. Enter `0` at any prompt to cancel. End of input also cancels the order. The module stores and calculates money in integer cents.

### Source and test files

| File | Purpose |
| --- | --- |
| [order_flow.h](src/order_flow.h) | Standalone order types and the menu and checkout callback contracts |
| [order_flow.c](src/order_flow.c) | Cart input, validation, pricing, order review, and confirmation |
| [order_demo.c](examples/order_demo.c) | Runnable C entry point, sample prices and balance, and CSV checkout |
| [test_order.c](tests/test_order.c) | Independent tests of the ordering flow |
| [test_order_demo.c](tests/test_order_demo.c) | Tests of receipt write and close failures |

### Run the ordering demo in VS Code

From the repository root, open a PowerShell terminal and run these commands.

```powershell
$demoExe = Join-Path $env:TEMP 'pizza-order-demo.exe'
$receipt = Join-Path $env:TEMP ('pizza-receipt-' + [guid]::NewGuid().ToString('N') + '.csv')
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Isrc src/order_flow.c examples/order_demo.c -o $demoExe
if ($LASTEXITCODE -eq 0) { & $demoExe $receipt }
```

Enter `1`, `2`, `3`, `2`, `2`, and `1`, pressing Enter after each choice. This orders two 12-inch Margherita pizzas on a thin and crispy crust for 58.00. After confirmation, run `Get-Content -LiteralPath $receipt` to view the saved receipt.

Each demo run starts with a sample balance of 100.00. A successful checkout writes one order and the remaining balance to a new CSV receipt. Use a new receipt path for each run.

| Crust | Base price |
| --- | ---: |
| 1. Thin and Crispy | 20.00 |
| 2. Hand Tossed | 25.00 |
| 3. Pan Pizza | 28.00 |
| 4. Whole Wheat | 27.00 |
| 5. Cheese-Stuffed Crust | 32.00 |

| Size | Surcharge |
| --- | ---: |
| 1. 10 inch | 0.00 |
| 2. 12 inch | 5.00 |
| 3. 14 inch | 10.00 |
| 4. 16 inch | 15.00 |

| Topping | Surcharge |
| --- | ---: |
| 1. Supreme | 8.00 |
| 2. Hawaiian | 6.00 |
| 3. Margherita | 4.00 |
| 4. BBQ Chicken | 7.00 |
| 5. Pepperoni | 7.00 |
| 6. Mushroom and Spinach | 5.00 |
| 7. Four Cheese | 9.00 |

For letters, decimals, signed numbers, out-of-range choices, and overlong input, the program displays the valid range and repeats the current prompt. Only a valid `1` at the confirmation prompt attempts checkout.

### Standalone flow and team integration

The standalone demo calls `order_flow_run` with sample menu options and callbacks. The private `order_flow.h` types use 64-bit unsigned IDs and signed integer cents. The team API reserves `include/order.h` for its shared business types and functions.

- `quote` looks up the selected combination and its unit price. If the combination is unavailable, the customer can choose again.
- `checkout` receives the account ID, item IDs, quantities, confirmed unit prices, and order total. The integrated callback must revalidate the quoted prices, check the balance, and record the debit and order together. On success, it returns the saved order ID. Insufficient funds, a price change, or a save failure must leave the balance and order history unchanged. Copy any order data the callback needs to retain before returning.

The team adapter will bind `AppServices.place_order`. It will match the incoming account ID against the stored customer session, read menu options through `menu_list`, and build an order draft. It will display the quote from `order_quote` and call `order_submit` only after confirmation. A changed quote requires a new confirmation. The team's order implementation also supplies `order_get`, `order_export_sales`, and `order_sales_snapshot_free`.

Implementing and linking these functions requires the team's canonical headers and the shared private storage transaction interface. The final integration check must verify that the order, the balance debit, and the next order ID are committed together and that an unsuccessful write preserves the previous state.

### Run module tests in VS Code

From the repository root, run the following in PowerShell. The test executable is built in the system temporary directory.

```powershell
$orderTest = Join-Path $env:TEMP 'pizza-order-tests.exe'
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Isrc src/order_flow.c tests/test_order.c -o $orderTest
if ($LASTEXITCODE -eq 0) { & $orderTest }
```

The expected result is `All 7 order test groups passed.` The tests cover multi-item totals, invalid input and retries at each step, cancellation, end of input, insufficient funds, price changes, save failures, amount overflow, empty menus, and the order size limit.

### Run receipt failure tests

These tests inject a write failure after the receipt file has been opened and a separate failure when closing it. Both cases check that checkout leaves the balance and confirmation ID unchanged and removes the incomplete receipt.

```powershell
$failureTest = Join-Path $env:TEMP 'pizza-receipt-tests.exe'
$writePath = Join-Path $env:TEMP ('pizza-write-' + [guid]::NewGuid() + '.csv')
$closePath = Join-Path $env:TEMP ('pizza-close-' + [guid]::NewGuid() + '.csv')
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Isrc src/order_flow.c tests/test_order_demo.c -o $failureTest
if ($LASTEXITCODE -eq 0) { & $failureTest $writePath $closePath }
```

### Saved test records

| Tested commit | Record | Coverage |
| --- | --- | --- |
| `647a09f` | [Numeric input and recovery](docs/testing/647a09f-numeric-input.txt) | 114 additional scenarios, including 96 invalid inputs across six prompts |
| `647a09f` | [Subtotals and receipt failures](docs/testing/647a09f-subtotals-and-receipt-failures.txt) | Multi-line subtotals, a successful CSV checkout, and two injected file failures |
| `1e44195` | [Shared API preparation regression](docs/testing/1e44195-shared-api-preparation-regression.txt) | 64-bit IDs, 140 menu combinations, and checkout after the standalone interface refactor |
| `7037078` | [Baseline checkout](docs/testing/7037078-baseline-checkout.txt) | Confirmation, cancellation, quantity and cart limits, file errors, and the original 140-combination pricing run |

These records cover the standalone ordering flow and demo. The shared account, order history, and storage transaction still require integration testing.
