# Pizza Ordering System

A C11 console application for the SOE103 group project. Customers can build a pizza and pay from a prepaid balance. The shop manager can maintain the menu and customer accounts and review paid sales.

[GitHub repository](https://github.com/XiaoruChang/pizza_order)

## Build and run

Use CMake 3.20 or later and a C11 compiler. From the repository root on Windows with MinGW:

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
.\build\pizza_order.exe
```

Windows builds use the system BCrypt library. Builds on other platforms link against the OpenSSL development library. With MSVC, use the default CMake generator and pass the selected configuration to the build and test commands.

From a submission package, run the supplied `pizza_order.exe` in a writable folder. The program opens `pizza.pizza` in the current working directory by default. You can also supply a different data file:

```powershell
.\pizza_order.exe .\my-shop.pizza
```

If you are running from a build directory, use the path to the executable shown in the build example. Each data file is intended for one running instance at a time.

## User guide

1. **Set up the shop.** On first run, create a manager username and an 8–64-byte password. Sign in as the manager and open **Edit pizza menu and prices**. Add at least one available crust, size and flavour. For a demonstration, use Thin Crust at 10.00, Medium at 2.00 and Cheese at 3.00.
2. **Create a customer account.** From the main menu, choose **Register customer**. Enter a name, telephone number and password, then save the account ID shown on screen.
3. **Place an order.** Sign in with the account ID and password. Choose **Deposit** to add funds, then **Place order**. Select one option from each category and enter the quantity. Review the cart and confirm payment. With a deposit of 100.00 and two pizzas using the example menu, the order total is 30.00 and the remaining balance is 70.00.
4. **Review the sale.** The customer menu shows the balance and order history and lets the customer edit their profile. In the manager menu, **Sales statistics** shows paid orders, quantities and revenue by flavour. **Manage customers** lets the manager add, edit, deactivate and reactivate accounts.
5. **Reopen the shop.** Exit from the main menu and launch the program again with the same data file. Saved records are restored. If the file is damaged, the program reports an error and preserves it.

The manager password is set at first run, and passwords are hidden when typed in an interactive console. Order history displays local date and time as `YYYY-MM-DD HH:MM:SS`. The data file stores UTC timestamps.

## Code layout

| Path | Purpose |
| --- | --- |
| `include/` | Public C types, function signatures and interface contracts |
| `src/main.c`, `src/adapters.c`, `src/input.c` | Program entry point, business callbacks and input validation |
| `src/app.c`, `src/sales.c` | Customer and manager menus and read-only sales statistics |
| `src/account.c`, `src/credential.c` | Customer accounts, authentication and salted PBKDF2 password verification |
| `src/menu.c`, `src/pricing.c` | Menu management and pricing |
| `src/order.c`, `src/wallet*.c` | Checkout, history, sales snapshots, account balances and deposits |
| `src/storage.c`, `src/state_private.h` | Private `AppState`, versioned data files and transactional saves |
| `tests/` | Automated module, integration and CLI checks |

Prices and balances are stored as integer cents. Checkout saves the paid order, the debit and the next order ID together. The order keeps its original names and prices for history and sales. Sales groups lines by flavour ID and adds the stored line subtotals.

`pizza_demo` shows a fixed in-memory sales example. In that executable, choose the manager menu (2), then sales statistics (3), to see two paid orders, five pizzas and revenue of 151.50. `examples/order_demo.c` demonstrates a standalone CSV receipt. Use `pizza_order.exe` for the full application.

## Checks and collaboration

Run the 12 registered tests after building. The second pair of CMake commands builds the public-header contract checks.

```powershell
ctest --test-dir build --output-on-failure
cmake -S contracts -B build/contracts -G "MinGW Makefiles"
cmake --build build/contracts
```

The group developed on personal Git branches and integrated the work through five pull requests into `main`. The team keeps credentials, runtime data, local configuration and build outputs out of Git.

See the [public API contract](docs/public-api.md), [integration notes](docs/integration.md), [verification scope](docs/local-integration.md) and [team workflow](docs/teamwork.md). The module reports under `docs/` and the logs in `docs/testing/` identify the revisions they tested.
