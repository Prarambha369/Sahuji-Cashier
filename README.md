# Sahuji Cashier System

[![CI](https://github.com/Prarambha369/Sahuji-Cashier/actions/workflows/ci.yml/badge.svg)](https://github.com/Prarambha369/Sahuji-Cashier/actions/workflows/ci.yml)
[![Apache License 2.0](https://img.shields.io/badge/License-Apache%202.0-red.svg)](LICENSE)
[![GitHub Stars](https://img.shields.io/github/stars/Prarambha369/Sahuji-Cashier.svg?style=social)](https://github.com/Prarambha369/Sahuji-Cashier)
[![HackaTime](https://hackatime-badge.hackclub.com/U0894AG5K1C/-SAHUJI-CASHIER)](https://hackatime.hackclub.com/U0894AG5K1C)

**SAHUJI** is a small point-of-sale app for corner shops that runs in a terminal. It handles stock, customer IDs, multi-item bills with cash and change, printable receipts and daily sales reports. It is plain C++17 with one dependency (OpenSSL, for password hashing), keeps its data in readable CSV files, and builds on Linux, macOS and Windows.

---

## Contents
- [Features](#features)
- [Quick start](#quick-start)
- [Using the app](#using-the-app)
- [Data files](#data-files)
- [Tests](#tests)
- [Project structure](#project-structure)
- [Security](#security)
- [Troubleshooting](#troubleshooting)
- [Roadmap](#roadmap)
- [Contributing](#contributing)
- [License](#license)

---

## Features

| Area | What you get |
| --- | --- |
| **Checkout** | Cart with several items per bill, remove items before paying, cash received and change, stock checked before anything is saved |
| **Receipts** | Printed on screen and saved as `receipts/bill-000001.txt`; any old bill can be reprinted from the admin menu |
| **Inventory** | Add, view, edit, delete (with confirmation) and refill products; product IDs must be unique |
| **Pricing** | MRP + tax %, then discount %, rounded to 2 decimals; the tax portion is shown on every receipt |
| **Low-stock alerts** | Items with 5 or fewer units are marked `LOW`/`OUT`, and you get a warning when you log in as admin |
| **Sales report** | Bills, units, revenue, tax and average bill for all time, today, a month (`2026-12`) or a day (`2026-12-01`), plus the top 10 products |
| **Customers** | 4-digit customer IDs that are never reused; registering an existing citizenship number shows the ID it already has; spend per customer and a **top customer** (for the gift hamper) |
| **Input checks** | Numbers are parsed strictly, percentages must be 0–100, negative or zero quantities are refused, and you can type `back` at any prompt |
| **Admin security** | No default password: you create one on first run, and it is stored only as a salted SHA-256 hash |
| **Safe storage** | Each file is written to a temp file and then renamed over the old one. A sale saves completely or not at all. Damaged lines are kept in the file and flagged when you log in as admin, never deleted. Commas in names are quoted, and files from older versions still load |

### Screenshots

These are real captures from the current build.

**Main menu**
```text
			==============================
			   SAHUJI Cashier App
			==============================

1. Customer ID (generate / look up)
2. Admin
3. User (shop & checkout)
4. Exit
```

**Checkout and receipt**
```text
--- Cart ---
ID      Item                       Qty     Price      Total
101     Wai Wai Noodles              5     22.60     113.00
103     Lux Soap                     2     55.94     111.88
102     DDC Milk 1L                  1     90.00      90.00
Total (tax incl.)                                    314.88
Cash received (blank = exact amount, 'back' to keep shopping): 500

Purchase successful!

============================================
              SAHUJI CASHIER
============================================
Bill No : 000001
Date    : 2026-12-01 14:02:59
Customer: Hari Sharma (ID 9890)
--------------------------------------------
Item                   Qty    Price    Total
--------------------------------------------
Wai Wai Noodles          5    22.60   113.00
Lux Soap                 2    55.94   111.88
DDC Milk 1L              1    90.00    90.00
--------------------------------------------
Tax included                           25.88
TOTAL                                 314.88
Cash                                  500.00
Change                                185.12
============================================
        Thank you for shopping with us!
Receipt saved to ./receipts/bill-000001.txt
```

**Admin: sales report, low stock, top customer**
```text
! 1 product(s) are low on stock. See option 10.

--- Sales Report (all time) ---
Bills       : 1
Units sold  : 8
Revenue     : 314.88
Tax incl.   : 25.88
Avg. bill   : 314.88

Top products:
ID      Name                      Units     Revenue
101     Wai Wai Noodles               5      113.00
103     Lux Soap                      2      111.88
102     DDC Milk 1L                   1       90.00

--- Low-Stock Alerts (qty <= 5) ---
ID      Name                        Qty        MRP       Price
--------------------------------------------------------------
102     DDC Milk 1L                   2      90.00       90.00  LOW

--- Customers ---
ID      Name                  Citizenship      Bills       Spent
9890    Hari Sharma           CIT-77               1      314.88

Top customer (gift hamper): Hari Sharma (ID 9890), 1 bill(s), 314.88 spent
```

📹 [Video walkthrough](https://hc-cdn.hel1.your-objectstorage.com/s/v3/36e0dd2a5c46fef6a8141f9dc83062cd44e5cfa5_sahuji_app_run.mp4) (recorded on an earlier version)

---

## Quick start

You need a C++17 compiler and the OpenSSL development headers.

### Linux

```sh
# Debian / Ubuntu
sudo apt install g++ libssl-dev
# Fedora: sudo dnf install gcc-c++ openssl-devel
# Arch:   sudo pacman -S gcc openssl

g++ -std=c++17 sahuji.cpp -o sahuji -lcrypto
./sahuji
```

### macOS

```sh
brew install openssl@3
clang++ -std=c++17 sahuji.cpp -o sahuji -I"$(brew --prefix openssl@3)/include" -L"$(brew --prefix openssl@3)/lib" -lcrypto
./sahuji
```

### Windows (MSYS2)

Install [MSYS2](https://www.msys2.org/), open the **UCRT64** shell, then:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-openssl
g++ -std=c++17 sahuji.cpp -o sahuji.exe -lcrypto
./sahuji.exe
```

### CMake (any platform, also builds the tests)

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/sahuji
```

CI builds and tests every one of these on Ubuntu (GCC and Clang), macOS and Windows.

---

## Using the app

The main menu has four options. At any prompt, type `back` (or `menu` / `exit`) to cancel.

### 1. Customer ID
Enter a citizenship number. If it is new, you are asked for a name and age, and a unique 4-digit customer ID is created. If it is already registered, the existing ID is shown, so nobody ends up with two IDs.

### 2. Admin
The first time you open it, you create an admin password (at least 8 characters, entered twice). After that you log in with it; three wrong attempts send you back to the main menu.

| # | Option | Notes |
|---|---|---|
| 1 | Add Product | ID, name, mfg date, cost price, MRP, quantity, tax %, discount %. Duplicate IDs are refused |
| 2 | View Product Details | Full record including selling price and a low-stock flag |
| 3 | View All Products | Table with `LOW` / `OUT` markers |
| 4 | Edit Product | Press Enter on a field to keep it; an invalid number asks again |
| 5 | Delete Product | Asks for confirmation first |
| 6 | Refill Product Stock | Adds to the current quantity |
| 7 | View Bills | Every bill with its number, date, customer and line items |
| 8 | Change Admin Password | Stored with a new random salt |
| 9 | Sales Report | Choose all time, `today`, `YYYY-MM` or `YYYY-MM-DD` |
| 10 | Low-Stock Alerts | Products with 5 or fewer units, lowest first |
| 11 | Customers & Top Customer | Bills and spend per customer, plus the top spender |
| 12 | Reprint / Export Receipt | Shows the receipt saved at checkout (with cash and change), or rebuilds it if the file is gone |
| 0 | Back to Main Menu | |

### 3. User (shop & checkout)
1. Enter your customer ID, or answer `n` to shop as a guest.
2. Type a product ID and a quantity to add it to the cart. Repeat for more items.
3. `cart` shows the cart, and `remove` takes an item out.
4. `checkout` asks for the cash received (press Enter for the exact amount), shows the change, deducts the stock, records the bill and saves the receipt.
5. `back` leaves; if the cart has items, you are asked before they are discarded.

---

## Data files

Everything lives in the current directory. Set `SAHUJI_DATA_DIR` to keep it somewhere else:

```sh
SAHUJI_DATA_DIR=~/shop-data ./sahuji
```

| File | Contents |
|---|---|
| `products.dat` | `id,name,mfg_date,cost_price,mrp,qty,tax,discount` |
| `customers.dat` | `name,citizenship,age,id` |
| `bills.dat` | `bill_no,timestamp,customer_id,customer_name,product_id,product_name,unit_price,qty,line_total,tax` (one row per item) |
| `adminpwd.dat` | `salt_hex:sha256_hex` (never the password itself) |
| `receipts/bill-NNNNNN.txt` | Plain-text receipts |

All of these are CSV files you can open in a spreadsheet. Data from earlier versions keeps working: old `products.dat` and `customers.dat` load as they are, and old 7-column bill rows are shown as "legacy" bills and kept unchanged.

The app is built for **one register per data folder**. Don't run two copies on the same data folder at the same time, or both may hand out the same bill number.

---

## Tests

```sh
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

- **`sahuji_tests`** (`tests/test_main.cpp`): 45 tests using a small built-in harness, so there is nothing extra to install. They cover pricing and rounding, strict number parsing, CSV quoting, save/load round-trips, loading files from older versions, unique customer IDs, cart limits, checkout and stock deduction (including rollback when a save fails), keeping damaged lines, receipts, sales reports, low stock, and password hashing (including records written by the previous release). They also run whole scripted sessions through the menus: admin setup, product edits with bad input, shopping, checkout, reports, and running out of input.
- **`cli_smoke`** (`tests/cli_smoke.sh`, Linux/macOS): pipes a real session into the compiled binary and checks the receipt, the files it writes, and that it exits when input ends.

To run a single group: `./build/sahuji_tests checkout`.

---

## Project structure

```text
.
├── sahuji.cpp            # main(): wires the app to stdin/stdout
├── sahuji_cli.hpp        # Interactive menus (App class), driven by any istream/ostream
├── sahuji_core.hpp       # Logic with no console I/O: pricing, CSV storage, cart/checkout,
│                         #   receipts, reports, admin password hashing
├── tests/
│   ├── test_harness.hpp  # Tiny dependency-free test framework
│   ├── test_main.cpp     # Unit + scripted end-to-end tests
│   └── cli_smoke.sh      # Pipes a session into the real binary
├── CMakeLists.txt
├── .github/workflows/ci.yml
├── SECURITY.md
└── LICENSE
```

Because the code is header-only, `g++ sahuji.cpp -lcrypto` builds the whole app with no build system.

---

## Security

- There is no default admin password; you must create one on first run.
- The password is stored as `SHA-256(salt || password)` with a random 16-byte salt from OpenSSL. It is compared in constant time, and the plaintext is never written to disk.
- If a plaintext `adminpwd.txt` from a very old version is still around, it is ignored and deleted as soon as a new password is saved.

See [SECURITY.md](SECURITY.md) for details and limits.

---

## Troubleshooting

- **`openssl/sha.h: No such file or directory`**: install the OpenSSL headers (`libssl-dev`, `openssl-devel` or `openssl@3`; see [Quick start](#quick-start)).
- **Forgot the admin password?** Delete `adminpwd.dat` and open Admin again to create a new one. Products, customers and bills are not affected.
- **"N line(s) that could not be read" at admin login:** a line in that `.dat` file is damaged or was edited by hand. The app ignores it but keeps it in the file. Fix or delete that line.
- **"adminpwd.dat is damaged or unreadable":** the app will not let anyone set a new password over a damaged file. Restore it from a backup, or delete it to set a new password.
- **Where are my receipts?** In `receipts/` next to the data files, or under `$SAHUJI_DATA_DIR`.

---

## Roadmap

- [ ] Switch password hashing to PBKDF2 (`PKCS5_PBKDF2_HMAC`), migrating existing records automatically
- [ ] Payment methods other than cash (card / QR wallet), recorded on the bill
- [ ] Returns and refunds that put stock back
- [ ] Barcode / product-name search at checkout
- [ ] Configurable shop name, address and PAN/VAT number on receipts
- [ ] Optional SQLite storage for larger shops (and safe use by several registers at once)
- [ ] Loyalty points based on customer spend

Ideas and pull requests are welcome.

---

## Contributing

1. Fork the repository and create a branch.
2. Make your change and add a test in `tests/test_main.cpp` if it changes behaviour.
3. Run `cmake --build build && ctest --test-dir build` before you push.
4. Keep the code portable (Linux, macOS, Windows) and keep it free of new dependencies.
5. Open a pull request. Report bugs in [Issues](https://github.com/Prarambha369/Sahuji-Cashier/issues).

---

## License

This project is licensed under the [Apache License 2.0](LICENSE).

---

**Enjoy using Sahuji Cashier System! made with <3 by Praarmbha**
