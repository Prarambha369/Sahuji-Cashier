// Unit and scripted end-to-end tests for SAHUJI Cashier.
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#include "../sahuji_cli.hpp"
#include "test_harness.hpp"

using namespace sahuji;
namespace fs = std::filesystem;

// Fresh, empty data directory per test; removed afterwards.
struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() / ("sahuji-test-" + std::to_string(rd()) + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    std::string str() const { return path.string(); }
    void write(const std::string& file, const std::string& content) const {
        std::ofstream(path / file) << content;
    }
    std::string read(const std::string& file) const {
        std::ifstream f(path / file);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }
};

static Product make_product(int id, const std::string& name, double mrp, double qty, double tax = 0,
                            double discount = 0, double cost = 0) {
    Product p;
    p.id = id;
    p.name = name;
    p.mfg_date = "01-01-26";
    p.cost_price = cost;
    p.mrp = mrp;
    p.qty = qty;
    p.tax = tax;
    p.discount = discount;
    return p;
}

// Runs the whole app against a script of input lines; returns everything it printed.
static std::string run_script(const TempDir& dir, const std::vector<std::string>& lines) {
    std::string script;
    for (const auto& l : lines) script += l + "\n";
    std::istringstream in(script);
    std::ostringstream out;
    App app(Store(dir.str()), in, out);
    app.run();
    return out.str();
}

// ===================================================================== pricing
TEST_CASE("pricing: tax then discount") {
    Product p = make_product(1, "Soap", 100, 10, 13, 10);
    CHECK_NEAR(p.selling_price(), 101.70);  // 100 + 13% = 113, -10% = 101.70
    CHECK_NEAR(p.unit_tax(), 11.70);
}

TEST_CASE("pricing: no tax, no discount") {
    Product p = make_product(1, "Rice", 80, 10);
    CHECK_NEAR(p.selling_price(), 80.0);
    CHECK_NEAR(p.unit_tax(), 0.0);
}

TEST_CASE("pricing: 100% discount is free") {
    Product p = make_product(1, "Sample", 25, 1, 13, 100);
    CHECK_NEAR(p.selling_price(), 0.0);
}

TEST_CASE("money formatting and rounding") {
    CHECK_EQ(money(2), std::string("2.00"));
    CHECK_EQ(money(1.005 + 1e-9), std::string("1.01"));
    CHECK_EQ(qty_str(3), std::string("3"));
    CHECK_EQ(qty_str(1.5), std::string("1.5"));
    CHECK_EQ(qty_str(0.25), std::string("0.25"));
}

// =================================================================== parsing
TEST_CASE("parse_int is strict") {
    int v = 0;
    CHECK(parse_int(" 42 ", v) && v == 42);
    CHECK(parse_int("-7", v) && v == -7);
    CHECK(!parse_int("12abc", v));
    CHECK(!parse_int("", v));
    CHECK(!parse_int("1.5", v));
    CHECK(!parse_int("99999999999", v));
}

TEST_CASE("parse_double is strict and finite") {
    double d = 0;
    CHECK(parse_double("3.25", d) && d == 3.25);
    CHECK(parse_double(" 10 ", d) && d == 10);
    CHECK(!parse_double("abc", d));
    CHECK(!parse_double("5kg", d));
    CHECK(!parse_double("nan", d));
    CHECK(!parse_double("inf", d));
    CHECK(!parse_double("", d));
}

TEST_CASE("validate_product catches bad records") {
    Product p = make_product(1, "Soap", 10, 5, 13, 5);
    CHECK_EQ(validate_product(p), std::string(""));
    Product bad = p;
    bad.id = 0;
    CHECK(!validate_product(bad).empty());
    bad = p; bad.name = "  ";
    CHECK(!validate_product(bad).empty());
    bad = p; bad.qty = -1;
    CHECK(!validate_product(bad).empty());
    bad = p; bad.tax = 101;
    CHECK(!validate_product(bad).empty());
    bad = p; bad.discount = -5;
    CHECK(!validate_product(bad).empty());
    bad = p; bad.mrp = -0.01;
    CHECK(!validate_product(bad).empty());
}

// ======================================================================= CSV
TEST_CASE("csv: escape and split round-trip") {
    std::vector<std::string> fields = {"plain", "with, comma", "with \"quotes\"", "", "end"};
    CHECK(csv_split(csv_join(fields)) == fields);
    CHECK_EQ(csv_escape("plain"), std::string("plain"));
    CHECK_EQ(csv_escape("a,b"), std::string("\"a,b\""));
    CHECK_EQ(csv_split("1,Soap,01-01-25\r").size(), size_t(3));
}

// =============================================================== persistence
TEST_CASE("products: save/load round-trip keeps commas and precision") {
    TempDir d;
    Store s(d.str());
    std::vector<Product> v = {make_product(1, "Biscuit, family pack", 12.345678, 3.5, 13, 5, 9.99),
                              make_product(2, "Tea \"Gold\"", 250, 40)};
    CHECK(s.save_products(v));
    auto back = s.load_products();
    CHECK_EQ(back.size(), size_t(2));
    CHECK_EQ(back[0].name, std::string("Biscuit, family pack"));
    CHECK_NEAR(back[0].mrp, 12.345678);
    CHECK_NEAR(back[0].qty, 3.5);
    CHECK_EQ(back[1].name, std::string("Tea \"Gold\""));
}

TEST_CASE("products: files from older versions still load") {
    TempDir d;
    d.write(PRODUCT_FILE, "1,Soap,01-01-25,10,20,50,13,5\n\n7,Rice,02-02-25,60,80,100,0,0\ngarbage line\n");
    auto v = Store(d.str()).load_products();
    CHECK_EQ(v.size(), size_t(2));
    CHECK_EQ(v[0].name, std::string("Soap"));
    CHECK_NEAR(v[0].selling_price(), 21.47);  // 20 * 1.13 * 0.95
    CHECK_EQ(v[1].id, 7);
}

TEST_CASE("customers: save/load round-trip and legacy format") {
    TempDir d;
    d.write(CUSTOMER_FILE, "Ram Bahadur,12-34-56,30,4821\n");
    Store s(d.str());
    auto v = s.load_customers();
    CHECK_EQ(v.size(), size_t(1));
    CHECK_EQ(v[0].id, 4821);
    v.push_back({"Sita, Jr.", "99", 22, 1234});
    CHECK(s.save_customers(v));
    auto back = s.load_customers();
    CHECK_EQ(back.size(), size_t(2));
    CHECK_EQ(back[1].name, std::string("Sita, Jr."));
}

TEST_CASE("bills: legacy 7-field rows load and are written back unchanged") {
    TempDir d;
    d.write(BILL_FILE, "0,Guest,Soap,1,21.47,2,42.94\n4821,Ram,Rice,7,80,1,80\n");
    Store s(d.str());
    auto v = s.load_bills();
    CHECK_EQ(v.size(), size_t(2));
    CHECK_EQ(v[0].bill_no, 0);
    CHECK_EQ(v[0].product_name, std::string("Soap"));
    CHECK_NEAR(v[0].line_total, 42.94);
    CHECK_EQ(v[1].customer_id, 4821);
    CHECK(s.save_bills(v));
    CHECK_EQ(d.read(BILL_FILE), std::string("0,Guest,Soap,1,21.47,2,42.94\n4821,Ram,Rice,7,80,1,80\n"));
}

TEST_CASE("store: missing files load as empty") {
    TempDir d;
    Store s(d.str());
    CHECK(s.load_products().empty());
    CHECK(s.load_customers().empty());
    CHECK(s.load_bills().empty());
}

// =============================================================== customer IDs
TEST_CASE("customer IDs are 4-digit and unique") {
    std::mt19937 rng(42);
    std::vector<Customer> cs;
    for (int i = 0; i < 500; ++i) {
        int id = new_customer_id(cs, rng);
        CHECK(id >= CUSTOMER_ID_MIN && id <= CUSTOMER_ID_MAX);
        CHECK(find_customer(cs, id) < 0);
        cs.push_back({"c", std::to_string(i), 20, id});
    }
}

TEST_CASE("customer IDs: returns 0 when the range is exhausted") {
    std::mt19937 rng(1);
    std::vector<Customer> cs;
    for (int id = CUSTOMER_ID_MIN; id <= CUSTOMER_ID_MAX; ++id) cs.push_back({"c", "x", 20, id});
    CHECK_EQ(new_customer_id(cs, rng), 0);
    cs.pop_back();  // frees 9999
    CHECK_EQ(new_customer_id(cs, rng), CUSTOMER_ID_MAX);
}

// ====================================================================== cart
TEST_CASE("cart: totals, merging and tax") {
    Cart c;
    Product soap = make_product(1, "Soap", 100, 10, 13, 10);  // 101.70 each, tax 11.70
    Product rice = make_product(2, "Rice", 80, 5);
    CHECK_EQ(c.add(soap, 2), std::string(""));
    CHECK_EQ(c.add(rice, 1.5), std::string(""));
    CHECK_EQ(c.add(soap, 1), std::string(""));
    CHECK_EQ(c.items().size(), size_t(2));
    CHECK_NEAR(c.quantity_of(1), 3);
    CHECK_NEAR(c.total(), 3 * 101.70 + 1.5 * 80);
    CHECK_NEAR(c.tax_total(), 3 * 11.70);
}

TEST_CASE("cart: rejects zero, negative and over-stock quantities") {
    Cart c;
    Product p = make_product(1, "Soap", 10, 3);
    CHECK(!c.add(p, 0).empty());
    CHECK(!c.add(p, -5).empty());
    CHECK(!c.add(p, 4).empty());
    CHECK_EQ(c.add(p, 2), std::string(""));
    CHECK(!c.add(p, 2).empty());  // 2 already in cart, only 1 left
    CHECK_EQ(c.add(p, 1), std::string(""));
    CHECK(c.remove(1));
    CHECK(!c.remove(1));
    CHECK(c.empty());
}

// ================================================================== checkout
TEST_CASE("checkout: deducts stock, numbers bills and writes lines") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 100, 10, 13, 10), make_product(2, "Rice", 80, 5)});
    Cart c;
    c.add(s.load_products()[0], 2);
    c.add(s.load_products()[1], 1);
    auto r = checkout(s, c, 4821, "Ram", "2026-12-01 10:00:00");
    CHECK(r.ok);
    CHECK_EQ(r.lines.size(), size_t(2));
    CHECK_EQ(r.lines[0].bill_no, 1);
    CHECK_NEAR(bill_total(r.lines), 2 * 101.70 + 80);
    auto products = s.load_products();
    CHECK_NEAR(products[0].qty, 8);
    CHECK_NEAR(products[1].qty, 4);

    Cart c2;
    c2.add(products[1], 1);
    auto r2 = checkout(s, c2, GUEST_ID, "Guest");
    CHECK(r2.ok);
    CHECK_EQ(r2.lines[0].bill_no, 2);
    CHECK_EQ(s.load_bills().size(), size_t(3));
}

TEST_CASE("checkout: fails without writing when stock ran out meanwhile") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 10, 5)});
    Cart c;
    c.add(s.load_products()[0], 5);
    auto p = s.load_products();
    p[0].qty = 2;  // someone sold 3 in the meantime
    s.save_products(p);
    auto r = checkout(s, c, GUEST_ID, "Guest");
    CHECK(!r.ok);
    CHECK(s.load_bills().empty());
    CHECK_NEAR(s.load_products()[0].qty, 2);
}

TEST_CASE("checkout: empty cart is rejected") {
    TempDir d;
    Store s(d.str());
    Cart c;
    CHECK(!checkout(s, c, GUEST_ID, "Guest").ok);
}

TEST_CASE("bill numbers continue after legacy records") {
    std::vector<BillLine> v(2);
    v[0].bill_no = 0;
    v[1].bill_no = 7;
    CHECK_EQ(next_bill_no(v), 8);
    CHECK_EQ(next_bill_no({}), 1);
}

// ================================================================== receipts
TEST_CASE("receipt: shows lines, tax, total and change, and is saved to disk") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 100, 10, 13, 10)});
    Cart c;
    c.add(s.load_products()[0], 2);
    auto r = checkout(s, c, 4821, "Ram", "2026-12-01 10:00:00");
    std::string txt = format_receipt(r.lines, 250);
    CHECK_CONTAINS(txt, "Bill No : 000001");
    CHECK_CONTAINS(txt, "Customer: Ram (ID 4821)");
    CHECK_CONTAINS(txt, "203.40");  // total
    CHECK_CONTAINS(txt, "23.40");   // tax
    CHECK_CONTAINS(txt, "46.60");   // change from 250
    std::string path = save_receipt(s, r.lines, 250);
    CHECK(!path.empty());
    CHECK(fs::exists(path));
    CHECK_EQ(fs::path(path).filename().string(), std::string("bill-000001.txt"));
}

TEST_CASE("group_bills and find_bill") {
    std::vector<BillLine> v(4);
    v[0].bill_no = 1; v[1].bill_no = 0; v[2].bill_no = 1; v[3].bill_no = 2;
    auto g = group_bills(v);
    CHECK_EQ(g.size(), size_t(3));
    CHECK_EQ(g[0].size(), size_t(2));
    CHECK_EQ(find_bill(v, 1).size(), size_t(2));
    CHECK(find_bill(v, 0).empty());
    CHECK(find_bill(v, 9).empty());
}

// =================================================================== reports
static BillLine line(int bill, const std::string& ts, int cid, const std::string& cname, int pid,
                     const std::string& pname, double qty, double total, double tax = 0) {
    BillLine b;
    b.bill_no = bill; b.timestamp = ts; b.customer_id = cid; b.customer_name = cname;
    b.product_id = pid; b.product_name = pname; b.qty = qty; b.line_total = total; b.tax_amount = tax;
    b.unit_price = qty ? total / qty : 0;
    return b;
}

TEST_CASE("sales report: totals, top products and top customer") {
    std::vector<BillLine> v = {
        line(1, "2026-11-30 09:00:00", 4821, "Ram", 1, "Soap", 2, 40, 4),
        line(1, "2026-11-30 09:00:00", 4821, "Ram", 2, "Rice", 1, 80),
        line(2, "2026-12-01 10:00:00", 1234, "Sita", 2, "Rice", 3, 240),
        line(3, "2026-12-01 11:00:00", GUEST_ID, "Guest", 1, "Soap", 1, 20, 2),
        line(0, "", 4821, "Ram", 1, "Soap", 1, 20),  // legacy
    };
    SalesReport all = sales_report(v);
    CHECK_EQ(all.bill_count, 4);
    CHECK_NEAR(all.units, 8);
    CHECK_NEAR(all.revenue, 400);
    CHECK_NEAR(all.tax, 6);
    CHECK_EQ(all.by_product.front().name, std::string("Rice"));
    CHECK_NEAR(all.by_product.front().revenue, 320);
    CHECK_EQ(all.customers.size(), size_t(2));  // guests excluded
    CHECK_EQ(all.customers.front().name, std::string("Sita"));
    CHECK_NEAR(all.customers[1].spent, 140);
    CHECK_EQ(all.customers[1].bills, 2);

    SalesReport dec = sales_report(v, "2026-12");
    CHECK_EQ(dec.bill_count, 2);
    CHECK_NEAR(dec.revenue, 260);
    SalesReport day = sales_report(v, "2026-11-30");
    CHECK_EQ(day.bill_count, 1);
    CHECK_NEAR(day.revenue, 120);
}

TEST_CASE("low stock: lists products at or under the threshold, lowest first") {
    std::vector<Product> v = {make_product(1, "A", 1, 50), make_product(2, "B", 1, 5), make_product(3, "C", 1, 0),
                              make_product(4, "D", 1, 6)};
    auto low = low_stock(v);
    CHECK_EQ(low.size(), size_t(2));
    CHECK_EQ(low[0].id, 3);
    CHECK_EQ(low[1].id, 2);
}

// ============================================================ admin password
TEST_CASE("sha256 known vector") {
    CHECK_EQ(sha256_hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

TEST_CASE("admin password: set, verify, reject short, remove legacy file") {
    TempDir d;
    Store s(d.str());
    d.write(LEGACY_PWD_FILE, "admin\n");
    CHECK(!has_admin_password(s));
    CHECK(!set_admin_password(s, "short"));
    CHECK(set_admin_password(s, "correct horse"));
    CHECK(has_admin_password(s));
    CHECK(verify_admin_password(s, "correct horse"));
    CHECK(!verify_admin_password(s, "correct hors"));
    CHECK(!verify_admin_password(s, "admin"));
    CHECK(!fs::exists(d.path / LEGACY_PWD_FILE));
    std::string rec = d.read(ADMIN_PWD_FILE);
    CHECK(rec.find("correct horse") == std::string::npos);  // never plaintext
    CHECK_EQ(rec.size(), size_t(32 + 1 + 64 + 1));
}

TEST_CASE("admin password: records written by the previous release still verify") {
    TempDir d;
    const std::string salt = "00112233445566778899aabbccddeeff";
    d.write(ADMIN_PWD_FILE, salt + ":" + sha256_hex(salt + "password1") + "\n");
    Store s(d.str());
    CHECK(verify_admin_password(s, "password1"));
    CHECK(!verify_admin_password(s, "password2"));
}

TEST_CASE("admin password: malformed record is treated as missing") {
    TempDir d;
    d.write(ADMIN_PWD_FILE, "not-a-record\n");
    CHECK(!has_admin_password(Store(d.str())));
}

// ======================================================== scripted app runs
TEST_CASE("app: end of input exits cleanly instead of looping") {
    TempDir d;
    std::string out = run_script(d, {});
    CHECK_CONTAINS(out, "Input closed.");
    CHECK_CONTAINS(out, "Thank you for using the app!");
    out = run_script(d, {"2"});  // EOF in the middle of admin setup
    CHECK_CONTAINS(out, "Thank you for using the app!");
}

TEST_CASE("app: invalid main-menu choice and exit") {
    TempDir d;
    std::string out = run_script(d, {"9", "exit"});
    CHECK_CONTAINS(out, "Invalid choice.");
    CHECK(out.find("Input closed.") == std::string::npos);
}

TEST_CASE("app: admin setup, product management and validation") {
    TempDir d;
    std::string out = run_script(d, {
        "2",                                 // admin
        "short", "password1", "mismatch",    // too short, then mismatch
        "password1", "password1",            // first-time setup
        "wrong", "password1",                // login: one failure, then success
        "1", "1", "Soap, bath", "01-01-26", "10", "20", "50", "13", "5",           // add
        "1", "1", "2",                                                             // duplicate ID -> retry with 2
        "Rice", "02-02-26", "abc", "60", "-1", "80", "3", "150", "0", "0",          // bad numbers re-prompted
        "4", "1", "", "", "x", "12", "", "", "", "", "",                           // edit: bad cost then 12
        "6", "2", "-4", "7",                                                       // refill: negative rejected
        "3", "",                                                                   // view all
        "10", "",                                                                  // low stock
        "5", "2", "n",                                                             // delete cancelled
        "0", "exit"});
    CHECK_CONTAINS(out, "Password must be at least 8 characters");
    CHECK_CONTAINS(out, "Passwords do not match");
    CHECK_CONTAINS(out, "Admin password created");
    CHECK_CONTAINS(out, "Incorrect password. Attempts left: 2");
    CHECK_CONTAINS(out, "Product added! Selling price: 21.47");
    CHECK_CONTAINS(out, "A product with ID 1 already exists");
    CHECK_CONTAINS(out, "Please enter a number of at least 0");
    CHECK_CONTAINS(out, "Please enter a number between 0 and 100");
    CHECK_CONTAINS(out, "Invalid value.");
    CHECK_CONTAINS(out, "Product updated!");
    CHECK_CONTAINS(out, "Rice now has 10.");
    CHECK_CONTAINS(out, "Cancelled.");
    CHECK_CONTAINS(out, "All products are well stocked.");

    auto products = Store(d.str()).load_products();
    CHECK_EQ(products.size(), size_t(2));
    CHECK_EQ(products[0].name, std::string("Soap, bath"));
    CHECK_NEAR(products[0].cost_price, 12);
    CHECK_NEAR(products[1].qty, 10);
}

TEST_CASE("app: three wrong passwords lock the admin out") {
    TempDir d;
    set_admin_password(Store(d.str()), "password1");
    std::string out = run_script(d, {"2", "a", "b", "c", "exit"});
    CHECK_CONTAINS(out, "Attempts left: 0");
    CHECK(out.find("--- Admin Menu ---") == std::string::npos);
}

TEST_CASE("app: register customer, shop with a cart, pay and get a receipt") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 100, 10, 13, 10), make_product(2, "Rice", 80, 4)});
    std::string out = run_script(d, {
        "1", "CIT-001", "Ram Bahadur", "200", "30", "n",      // register (age 200 rejected)
        "1", "CIT-001", "n",                                   // look up again: no duplicate
        "exit"});
    CHECK_CONTAINS(out, "Customer ID generated: ");
    CHECK_CONTAINS(out, "Already registered: Ram Bahadur");
    auto customers = s.load_customers();
    CHECK_EQ(customers.size(), size_t(1));
    std::string cid = std::to_string(customers[0].id);

    out = run_script(d, {
        "3", "y", cid,
        "1", "-2", "0", "2",       // negative and zero rejected, then 2 soaps
        "2", "9",                  // more than stock
        "2", "4",                  // all the rice
        "99",                      // unknown product
        "cart",
        "remove", "1",             // remove soap
        "1", "1",                  // add one soap back
        "checkout", "100", "500",  // too little cash, then 500
        "exit"});
    CHECK_CONTAINS(out, "Welcome, Ram Bahadur!");
    CHECK_CONTAINS(out, "Please enter a number of at least 0.001");
    CHECK_CONTAINS(out, "Not enough stock. Available: 4.");
    CHECK_CONTAINS(out, "Product not found.");
    CHECK_CONTAINS(out, "Removed.");
    CHECK_CONTAINS(out, "Amount must be at least 421.70");
    CHECK_CONTAINS(out, "Purchase successful!");
    CHECK_CONTAINS(out, "78.30");  // change
    CHECK(fs::exists(d.path / RECEIPT_DIR / "bill-000001.txt"));

    auto products = s.load_products();
    CHECK_NEAR(products[0].qty, 9);
    CHECK_NEAR(products[1].qty, 0);
    auto bills = s.load_bills();
    CHECK_EQ(bills.size(), size_t(2));
    CHECK_EQ(bills[0].customer_id, customers[0].id);

    // Admin views reports for that sale.
    set_admin_password(s, "password1");
    out = run_script(d, {"2", "password1",
                         "7", "",
                         "9", "", "",
                         "10", "",
                         "11", "",
                         "12", "1", "",
                         "12", "42",
                         "0", "exit"});
    CHECK_CONTAINS(out, "product(s) are low on stock");
    CHECK_CONTAINS(out, "Bill #1");
    CHECK_CONTAINS(out, "Revenue     : 421.70");
    CHECK_CONTAINS(out, "OUT");
    CHECK_CONTAINS(out, "Top customer (gift hamper): Ram Bahadur");
    CHECK_CONTAINS(out, "(Saved receipt: ");  // reprint shows the checkout receipt...
    CHECK_CONTAINS(out, "Bill not found.");
    CHECK_CONTAINS(d.read(RECEIPT_DIR + "/bill-000001.txt"), "Change");  // ...and does not overwrite it

    fs::remove(d.path / RECEIPT_DIR / "bill-000001.txt");
    out = run_script(d, {"2", "password1", "12", "1", "", "0", "exit"});
    CHECK_CONTAINS(out, "Receipt saved to");  // regenerated when the file is gone
}

TEST_CASE("app: guest checkout and abandoning a cart") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(5, "Pen", 15, 100)});
    std::string out = run_script(d, {"3", "n", "5", "3", "back", "n", "checkout", "", "exit"});
    CHECK_CONTAINS(out, "Customer: Guest");
    CHECK_CONTAINS(out, "45.00");
    CHECK_NEAR(s.load_products()[0].qty, 97);

    out = run_script(d, {"3", "n", "5", "1", "back", "y", "exit"});
    CHECK_NEAR(s.load_products()[0].qty, 97);  // abandoned cart does not touch stock
    CHECK_EQ(s.load_bills().size(), size_t(1));
}

// ============================================================ data safety
TEST_CASE("store: damaged lines are kept when the file is saved again") {
    TempDir d;
    d.write(PRODUCT_FILE, "1,Soap,01-01-25,10,20,50,13,5\n2,Broken,row\n");
    Store s(d.str());
    CHECK_EQ(s.unreadable_lines(PRODUCT_FILE), size_t(1));
    auto v = s.load_products();
    CHECK_EQ(v.size(), size_t(1));
    v[0].qty = 49;
    CHECK(s.save_products(v));
    CHECK_EQ(d.read(PRODUCT_FILE), std::string("1,Soap,01-01-25,10,20,49,13,5\n2,Broken,row\n"));
}

TEST_CASE("store: large stock and amounts survive a save") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Bulk", 1234567.89, 99999999999.0)});
    auto v = s.load_products();
    CHECK_NEAR(v[0].qty, 99999999999.0);
    CHECK_NEAR(v[0].mrp, 1234567.89);
    CHECK_CONTAINS(d.read(PRODUCT_FILE), ",99999999999,");
}

TEST_CASE("checkout: nothing changes when the bills file cannot be written") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 10, 5)});
    fs::create_directories(d.path / (BILL_FILE + ".tmp"));  // blocks the temp file
    Cart c;
    c.add(s.load_products()[0], 2);
    auto r = checkout(s, c, GUEST_ID, "Guest");
    CHECK(!r.ok);
    CHECK_NEAR(s.load_products()[0].qty, 5);
    CHECK(s.load_bills().empty());
}

TEST_CASE("checkout: bill is rolled back when the stock update fails") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 10, 5)});
    Cart c;
    c.add(s.load_products()[0], 2);
    fs::create_directories(d.path / (PRODUCT_FILE + ".tmp"));
    auto r = checkout(s, c, GUEST_ID, "Guest");
    CHECK(!r.ok);
    CHECK(s.load_bills().empty());
    fs::remove_all(d.path / (PRODUCT_FILE + ".tmp"));
    CHECK_NEAR(s.load_products()[0].qty, 5);
}

TEST_CASE("sales report: a reused product ID does not merge two products") {
    std::vector<BillLine> v = {line(1, "2026-12-01 09:00:00", GUEST_ID, "Guest", 1, "Tea", 1, 50),
                               line(2, "2026-12-01 10:00:00", GUEST_ID, "Guest", 1, "Soap", 1, 20)};
    SalesReport r = sales_report(v);
    CHECK_EQ(r.by_product.size(), size_t(2));
    CHECK_EQ(r.by_product[0].name, std::string("Tea"));
}

TEST_CASE("app: a damaged password file blocks first-time setup") {
    TempDir d;
    d.write(ADMIN_PWD_FILE, "garbage\n");
    std::string out = run_script(d, {"2", "newpassword", "newpassword", "exit"});
    CHECK_CONTAINS(out, "is damaged or unreadable");
    CHECK(out.find("First-time setup") == std::string::npos);
    CHECK_EQ(d.read(ADMIN_PWD_FILE), std::string("garbage\n"));
}

TEST_CASE("app: admin login warns about unreadable data lines") {
    TempDir d;
    d.write(CUSTOMER_FILE, "Ram,1,30,4821\nnot a customer\n");
    set_admin_password(Store(d.str()), "password1");
    std::string out = run_script(d, {"2", "password1", "0", "exit"});
    CHECK_CONTAINS(out, "customers.dat has 1 line(s) that could not be read");
}

TEST_CASE("csv: literal quotes inside unquoted legacy fields are kept") {
    TempDir d;
    d.write(PRODUCT_FILE, "3,5\" PVC pipe,01-01-25,10,20,5,0,0\n");
    auto v = Store(d.str()).load_products();
    CHECK_EQ(v.size(), size_t(1));
    CHECK_EQ(v[0].name, std::string("5\" PVC pipe"));
}

TEST_CASE("report periods are validated") {
    CHECK(valid_period(""));
    CHECK(valid_period("2026-12"));
    CHECK(valid_period("2026-12-01"));
    CHECK(!valid_period("2026-1"));
    CHECK(!valid_period("2026-13"));
    CHECK(!valid_period("2026-12-32"));
    CHECK(!valid_period("december"));
    TempDir d;
    set_admin_password(Store(d.str()), "password1");
    std::string out = run_script(d, {"2", "password1", "9", "2026-1", "2026-12", "", "0", "exit"});
    CHECK_CONTAINS(out, "Please use YYYY-MM");
    CHECK_CONTAINS(out, "Sales Report (2026-12)");
}

TEST_CASE("checkout: selling the last fractional unit leaves exactly zero") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Rice", 80, 0.3)});
    Cart c;
    CHECK_EQ(c.add(s.load_products()[0], 0.1), std::string(""));
    CHECK_EQ(c.add(s.load_products()[0], 0.2), std::string(""));
    CHECK(checkout(s, c, GUEST_ID, "Guest").ok);
    CHECK(s.load_products()[0].qty == 0.0);
    CHECK_CONTAINS(d.read(PRODUCT_FILE), ",80,0,0,0");
}

TEST_CASE("app: view details, edit cancel, confirmed delete and password change") {
    TempDir d;
    Store s(d.str());
    s.save_products({make_product(1, "Soap", 100, 3, 13, 10, 60), make_product(2, "Rice", 80, 50)});
    set_admin_password(s, "password1");
    std::string out = run_script(d, {
        "2", "password1",
        "2", "1", "",                       // view details
        "4", "1", "New name", "back",       // edit cancelled at the date prompt
        "4", "2", "", "", "", "back",       // edit cancelled at a number prompt
        "5", "2", "y",                      // confirmed delete
        "8", "newpassword9", "newpassword9",
        "0",
        "2", "password1", "newpassword9",   // old password fails, new one works
        "0", "exit"});
    CHECK_CONTAINS(out, "Name: Soap");
    CHECK_CONTAINS(out, "Qty: 3 (LOW STOCK)");
    CHECK_CONTAINS(out, "Selling Price: 101.70");
    CHECK_CONTAINS(out, "Edit cancelled. Nothing saved.");
    CHECK_CONTAINS(out, "Product deleted!");
    CHECK_CONTAINS(out, "Admin password has been changed successfully");
    CHECK_CONTAINS(out, "Incorrect password. Attempts left: 2");
    auto products = s.load_products();
    CHECK_EQ(products.size(), size_t(1));
    CHECK_EQ(products[0].name, std::string("Soap"));
    CHECK(verify_admin_password(s, "newpassword9"));
    CHECK(!verify_admin_password(s, "password1"));
}

int main(int argc, char** argv) { return th::run_all(argc > 1 ? argv[1] : ""); }
