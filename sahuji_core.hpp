// sahuji_core.hpp - core logic for the SAHUJI Cashier app.
//
// Everything here is free of console I/O so it can be unit tested:
// pricing, CSV persistence, billing, reports and admin-password hashing.
// The interactive menus live in sahuji_cli.hpp.
#ifndef SAHUJI_CORE_HPP
#define SAHUJI_CORE_HPP

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <openssl/rand.h>
#include <openssl/sha.h>

namespace sahuji {

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
inline const std::string PRODUCT_FILE = "products.dat";
inline const std::string CUSTOMER_FILE = "customers.dat";
inline const std::string BILL_FILE = "bills.dat";
inline const std::string ADMIN_PWD_FILE = "adminpwd.dat";   // "salt_hex:hash_hex", never plaintext
inline const std::string LEGACY_PWD_FILE = "adminpwd.txt";  // old plaintext store; removed on migration
inline const std::string RECEIPT_DIR = "receipts";
constexpr std::size_t ADMIN_SALT_BYTES = 16;
constexpr std::size_t ADMIN_MIN_PWD_LEN = 8;
constexpr double LOW_STOCK_THRESHOLD = 5.0;
constexpr int CUSTOMER_ID_MIN = 1000;
constexpr int CUSTOMER_ID_MAX = 9999;
constexpr int GUEST_ID = 0;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
inline std::string trim(const std::string& s) {
    std::size_t start = s.find_first_not_of(" \t\n\r");
    if (start == std::string::npos) return "";
    std::size_t end = s.find_last_not_of(" \t\n\r");
    return s.substr(start, end - start + 1);
}

// Round half away from zero to 2 decimals (money).
inline double round2(double v) { return std::round(v * 100.0) / 100.0; }

inline std::string money(double v) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << round2(v);
    return oss.str();
}

// Format a quantity: no decimals for whole numbers, otherwise up to 3.
inline std::string qty_str(double q) {
    std::ostringstream oss;
    if (std::fabs(q - std::round(q)) < 1e-9) {
        oss << static_cast<long long>(std::llround(q));
    } else {
        oss << std::fixed << std::setprecision(3) << q;
        std::string s = oss.str();
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s;
    }
    return oss.str();
}

// Strict integer parse: the whole (trimmed) string must be an integer.
inline bool parse_int(const std::string& raw, int& out) {
    std::string s = trim(raw);
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (errno != 0 || end == s.c_str() || *end != '\0') return false;
    if (v < INT32_MIN || v > INT32_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

// Strict, finite floating-point parse.
inline bool parse_double(const std::string& raw, double& out) {
    std::string s = trim(raw);
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (errno != 0 || end == s.c_str() || *end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

inline bool is_percentage(double v) { return v >= 0.0 && v <= 100.0; }

// Text fields must be non-empty and single-line (commas are fine: CSV quoting handles them).
inline bool valid_text(const std::string& s) {
    return !trim(s).empty() && s.find('\n') == std::string::npos && s.find('\r') == std::string::npos;
}

// Report period filter: "", "YYYY-MM" or "YYYY-MM-DD".
inline bool valid_period(const std::string& p) {
    if (p.empty()) return true;
    if (p.size() != 7 && p.size() != 10) return false;
    for (std::size_t i = 0; i < p.size(); ++i) {
        bool dash = (i == 4 || i == 7);
        if (dash ? p[i] != '-' : !std::isdigit(static_cast<unsigned char>(p[i]))) return false;
    }
    int month = std::stoi(p.substr(5, 2));
    if (month < 1 || month > 12) return false;
    if (p.size() == 10) {
        int day = std::stoi(p.substr(8, 2));
        if (day < 1 || day > 31) return false;
    }
    return true;
}

inline std::string timestamp_now() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

// ---------------------------------------------------------------------------
// CSV (RFC 4180-ish). Plain fields are written unquoted, so files written by
// older versions of the app parse exactly as before.
// ---------------------------------------------------------------------------
inline std::string csv_escape(const std::string& field) {
    if (field.find_first_of(",\"\n\r") == std::string::npos) return field;
    std::string out = "\"";
    for (char c : field) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
    return out;
}

inline std::vector<std::string> csv_split(const std::string& line) {
    std::vector<std::string> fields;
    std::string cur;
    bool in_quotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
                else in_quotes = false;
            } else {
                cur += c;
            }
        } else if (c == '"' && cur.empty()) {  // only a leading quote starts a quoted field
            in_quotes = true;
        } else if (c == ',') {
            fields.push_back(cur);
            cur.clear();
        } else if (c != '\r') {
            cur += c;
        }
    }
    fields.push_back(cur);
    return fields;
}

inline std::string csv_join(const std::vector<std::string>& fields) {
    std::string out;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i) out += ',';
        out += csv_escape(fields[i]);
    }
    return out;
}

// 15 significant digits on disk: exact for any amount typed with up to 15 digits.
inline std::string num(double v) {
    std::ostringstream oss;
    oss << std::setprecision(15) << v;
    return oss.str();
}

// ---------------------------------------------------------------------------
// Domain model
// ---------------------------------------------------------------------------
struct Product {
    int id = 0;
    std::string name;
    std::string mfg_date;
    double cost_price = 0;
    double mrp = 0;
    double qty = 0;
    double tax = 0;       // percent, applied on MRP
    double discount = 0;  // percent, applied after tax

    // Price the customer pays per unit: MRP + tax, then discount.
    double selling_price() const {
        double gross = mrp + mrp * (tax / 100.0);
        return round2(gross - gross * (discount / 100.0));
    }
    // Tax portion of the selling price.
    double unit_tax() const { return round2(mrp * (tax / 100.0) * (1.0 - discount / 100.0)); }
    bool low_stock(double threshold = LOW_STOCK_THRESHOLD) const { return qty <= threshold; }
};

struct Customer {
    std::string name;
    std::string citizenship;
    int age = 0;
    int id = 0;
};

// One line of a bill. A bill (invoice) is all lines sharing a bill_no.
// bill_no == 0 marks a line imported from the pre-invoice bills.dat format.
struct BillLine {
    int bill_no = 0;
    std::string timestamp;
    int customer_id = GUEST_ID;
    std::string customer_name;
    int product_id = 0;
    std::string product_name;
    double unit_price = 0;
    double qty = 0;
    double line_total = 0;
    double tax_amount = 0;
};

// Validation for a product record. Returns an empty string when valid.
inline std::string validate_product(const Product& p) {
    if (p.id <= 0) return "Product ID must be a positive whole number.";
    if (!valid_text(p.name)) return "Product name cannot be empty.";
    if (!valid_text(p.mfg_date)) return "Manufacturing date cannot be empty.";
    if (p.cost_price < 0) return "Cost price cannot be negative.";
    if (p.mrp < 0) return "MRP cannot be negative.";
    if (p.qty < 0) return "Quantity cannot be negative.";
    if (!is_percentage(p.tax)) return "Tax must be between 0 and 100.";
    if (!is_percentage(p.discount)) return "Discount must be between 0 and 100.";
    return "";
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------
class Store {
public:
    explicit Store(std::string dir = ".") : dir_(std::move(dir)) {
        if (dir_.empty()) dir_ = ".";
        std::error_code ec;
        std::filesystem::create_directories(dir_, ec);
    }

    // SAHUJI_DATA_DIR overrides the data directory (default: current directory).
    static Store from_env() {
        const char* d = std::getenv("SAHUJI_DATA_DIR");
        return Store(d && *d ? d : ".");
    }

    const std::string& dir() const { return dir_; }
    std::string path(const std::string& file) const {
        return (std::filesystem::path(dir_) / file).string();
    }

    // --- row parsers (shared by load and save; save keeps rows they reject)
    // products: id,name,mfg_date,cost_price,mrp,qty,tax,discount
    static bool parse_product_row(const std::vector<std::string>& f, Product& p) {
        if (f.size() != 8) return false;
        if (!(parse_int(f[0], p.id) && parse_double(f[3], p.cost_price) && parse_double(f[4], p.mrp) &&
              parse_double(f[5], p.qty) && parse_double(f[6], p.tax) && parse_double(f[7], p.discount)))
            return false;
        p.name = f[1];
        p.mfg_date = f[2];
        return true;
    }
    // customers: name,citizenship,age,id
    static bool parse_customer_row(const std::vector<std::string>& f, Customer& c) {
        if (f.size() != 4 || !parse_int(f[2], c.age) || !parse_int(f[3], c.id)) return false;
        c.name = f[0];
        c.citizenship = f[1];
        return true;
    }
    // bills, current: bill_no,timestamp,customer_id,customer_name,product_id,product_name,unit_price,qty,line_total,tax
    //        legacy : customer_id,customer_name,product_name,product_id,price,qty,total
    static bool parse_bill_row(const std::vector<std::string>& f, BillLine& b) {
        if (f.size() == 10) {
            if (!(parse_int(f[0], b.bill_no) && b.bill_no > 0 && parse_int(f[2], b.customer_id) &&
                  parse_int(f[4], b.product_id) && parse_double(f[6], b.unit_price) && parse_double(f[7], b.qty) &&
                  parse_double(f[8], b.line_total) && parse_double(f[9], b.tax_amount)))
                return false;
            b.timestamp = f[1];
            b.customer_name = f[3];
            b.product_name = f[5];
            return true;
        }
        if (f.size() == 7) {
            if (!(parse_int(f[0], b.customer_id) && parse_int(f[3], b.product_id) && parse_double(f[4], b.unit_price) &&
                  parse_double(f[5], b.qty) && parse_double(f[6], b.line_total)))
                return false;
            b.bill_no = 0;
            b.customer_name = f[1];
            b.product_name = f[2];
            return true;
        }
        return false;
    }

    std::vector<Product> load_products() const { return load<Product>(PRODUCT_FILE, parse_product_row); }
    std::vector<Customer> load_customers() const { return load<Customer>(CUSTOMER_FILE, parse_customer_row); }
    std::vector<BillLine> load_bills() const { return load<BillLine>(BILL_FILE, parse_bill_row); }

    bool save_products(const std::vector<Product>& v) const {
        std::vector<std::vector<std::string>> rows;
        for (const auto& p : v)
            rows.push_back({std::to_string(p.id), p.name, p.mfg_date, num(p.cost_price), num(p.mrp), num(p.qty),
                            num(p.tax), num(p.discount)});
        return write_rows<Product>(PRODUCT_FILE, rows, parse_product_row);
    }
    bool save_customers(const std::vector<Customer>& v) const {
        std::vector<std::vector<std::string>> rows;
        for (const auto& c : v) rows.push_back({c.name, c.citizenship, std::to_string(c.age), std::to_string(c.id)});
        return write_rows<Customer>(CUSTOMER_FILE, rows, parse_customer_row);
    }
    bool save_bills(const std::vector<BillLine>& v) const {
        std::vector<std::vector<std::string>> rows;
        for (const auto& b : v) {
            if (b.bill_no == 0) {  // keep legacy rows in their original shape
                rows.push_back({std::to_string(b.customer_id), b.customer_name, b.product_name,
                                std::to_string(b.product_id), num(b.unit_price), num(b.qty), num(b.line_total)});
            } else {
                rows.push_back({std::to_string(b.bill_no), b.timestamp, std::to_string(b.customer_id),
                                b.customer_name, std::to_string(b.product_id), b.product_name, num(b.unit_price),
                                num(b.qty), num(b.line_total), num(b.tax_amount)});
            }
        }
        return write_rows<BillLine>(BILL_FILE, rows, parse_bill_row);
    }

    // Lines in a data file that could not be parsed (they are kept on save, never deleted).
    std::size_t unreadable_lines(const std::string& file) const {
        std::size_t n = 0;
        std::ifstream f(path(file));
        std::string line;
        while (std::getline(f, line)) {
            if (trim(line).empty()) continue;
            Product p; Customer c; BillLine b;
            auto fields = csv_split(line);
            bool ok = file == PRODUCT_FILE ? parse_product_row(fields, p)
                    : file == CUSTOMER_FILE ? parse_customer_row(fields, c)
                    : parse_bill_row(fields, b);
            if (!ok) ++n;
        }
        return n;
    }

private:
    std::string dir_;

    template <typename T, typename Parser>
    std::vector<T> load(const std::string& file, Parser parse) const {
        std::vector<T> v;
        std::ifstream f(path(file));
        std::string line;
        while (std::getline(f, line)) {
            if (trim(line).empty()) continue;
            T item;
            if (parse(csv_split(line), item)) v.push_back(item);
        }
        return v;
    }

    // Rewrites a data file. Lines the parser rejects (damaged or hand-edited) are
    // carried over verbatim at the end so a save never silently deletes them.
    // If the file exists but cannot be read, nothing is written.
    template <typename T, typename Parser>
    bool write_rows(const std::string& file, const std::vector<std::vector<std::string>>& rows, Parser parse) const {
        std::string target = path(file);
        std::vector<std::string> kept;
        if (std::filesystem::exists(target)) {
            std::ifstream in(target);
            if (!in) return false;
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (trim(line).empty()) continue;
                T item;
                if (!parse(csv_split(line), item)) kept.push_back(line);
            }
            if (in.bad()) return false;
        }
        std::string content;
        for (const auto& r : rows) content += csv_join(r) + '\n';
        for (const auto& l : kept) content += l + '\n';
        return atomic_write(target, content);
    }

public:
    // Write to "<path>.tmp" then rename over the target, so an interrupted save
    // never leaves a truncated file. On failure the target is left untouched.
    static bool atomic_write(const std::string& target, const std::string& content) {
        std::string tmp = target + ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f) return false;
            f << content;
            f.close();
            if (f.fail()) {
                std::remove(tmp.c_str());
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
            return false;
        }
        return true;
    }
};

// ---------------------------------------------------------------------------
// Lookups
// ---------------------------------------------------------------------------
inline int find_product(const std::vector<Product>& v, int id) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id) return static_cast<int>(i);
    return -1;
}

inline int find_customer(const std::vector<Customer>& v, int id) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id) return static_cast<int>(i);
    return -1;
}

inline int find_customer_by_citizenship(const std::vector<Customer>& v, const std::string& citizenship) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i].citizenship == citizenship) return static_cast<int>(i);
    return -1;
}

// Random 4-digit customer ID not already in use. Returns 0 if the range is full.
inline int new_customer_id(const std::vector<Customer>& existing, std::mt19937& rng) {
    std::set<int> used;
    for (const auto& c : existing) used.insert(c.id);
    const int span = CUSTOMER_ID_MAX - CUSTOMER_ID_MIN + 1;
    if (static_cast<int>(used.size()) >= span) return 0;
    std::uniform_int_distribution<int> dist(CUSTOMER_ID_MIN, CUSTOMER_ID_MAX);
    for (int attempt = 0; attempt < 1000; ++attempt) {
        int id = dist(rng);
        if (!used.count(id)) return id;
    }
    for (int id = CUSTOMER_ID_MIN; id <= CUSTOMER_ID_MAX; ++id)
        if (!used.count(id)) return id;
    return 0;
}

inline std::mt19937& default_rng() {
    static std::mt19937 rng{std::random_device{}()};
    return rng;
}

// ---------------------------------------------------------------------------
// Cart / checkout
// ---------------------------------------------------------------------------
struct CartItem {
    int product_id = 0;
    std::string name;
    double unit_price = 0;
    double unit_tax = 0;
    double qty = 0;
    double line_total() const { return round2(unit_price * qty); }
    double tax_total() const { return round2(unit_tax * qty); }
};

class Cart {
public:
    // Adds qty of product p (merging with an existing line). Returns "" or an error.
    std::string add(const Product& p, double qty) {
        if (!(qty > 0)) return "Quantity must be greater than zero.";
        double in_cart = quantity_of(p.id);
        if (in_cart + qty > p.qty + 1e-9) {
            return "Not enough stock. Available: " + qty_str(p.qty - in_cart) + ".";
        }
        for (auto& it : items_) {
            if (it.product_id == p.id) {
                it.qty += qty;
                return "";
            }
        }
        items_.push_back({p.id, p.name, p.selling_price(), p.unit_tax(), qty});
        return "";
    }
    bool remove(int product_id) {
        auto it = std::find_if(items_.begin(), items_.end(), [&](const CartItem& c) { return c.product_id == product_id; });
        if (it == items_.end()) return false;
        items_.erase(it);
        return true;
    }
    double quantity_of(int product_id) const {
        for (const auto& it : items_)
            if (it.product_id == product_id) return it.qty;
        return 0;
    }
    double total() const {
        double t = 0;
        for (const auto& it : items_) t += it.line_total();
        return round2(t);
    }
    double tax_total() const {
        double t = 0;
        for (const auto& it : items_) t += it.tax_total();
        return round2(t);
    }
    bool empty() const { return items_.empty(); }
    const std::vector<CartItem>& items() const { return items_; }
    void clear() { items_.clear(); }

private:
    std::vector<CartItem> items_;
};

inline int next_bill_no(const std::vector<BillLine>& bills) {
    int mx = 0;
    for (const auto& b : bills) mx = std::max(mx, b.bill_no);
    return mx + 1;
}

struct CheckoutResult {
    bool ok = false;
    std::string error;
    std::vector<BillLine> lines;  // the new bill
};

// Commits a cart: re-checks stock against the products on disk, deducts it and
// appends one bill. Nothing is written if any line fails.
inline CheckoutResult checkout(const Store& store, const Cart& cart, int customer_id,
                               const std::string& customer_name, const std::string& timestamp = timestamp_now()) {
    CheckoutResult r;
    if (cart.empty()) { r.error = "Cart is empty."; return r; }
    std::vector<Product> products = store.load_products();
    for (const auto& it : cart.items()) {
        int idx = find_product(products, it.product_id);
        if (idx < 0) { r.error = "Product " + std::to_string(it.product_id) + " no longer exists."; return r; }
        if (products[idx].qty + 1e-9 < it.qty) { r.error = "Not enough stock for " + it.name + "."; return r; }
    }
    std::vector<BillLine> bills = store.load_bills();
    int bill_no = next_bill_no(bills);
    for (const auto& it : cart.items()) {
        int idx = find_product(products, it.product_id);
        products[idx].qty -= it.qty;
        if (products[idx].qty < 1e-9) products[idx].qty = 0;
        BillLine b;
        b.bill_no = bill_no;
        b.timestamp = timestamp;
        b.customer_id = customer_id;
        b.customer_name = customer_name;
        b.product_id = it.product_id;
        b.product_name = it.name;
        b.unit_price = it.unit_price;
        b.qty = it.qty;
        b.line_total = it.line_total();
        b.tax_amount = it.tax_total();
        r.lines.push_back(b);
    }
    bills.insert(bills.end(), r.lines.begin(), r.lines.end());
    // Record the bill first: if that fails nothing has changed. If the stock
    // update then fails, remove the bill again so the sale is all-or-nothing.
    if (!store.save_bills(bills)) {
        r.error = "Could not save bills file. Nothing was charged.";
        r.lines.clear();
        return r;
    }
    if (!store.save_products(products)) {
        bills.resize(bills.size() - r.lines.size());
        if (!store.save_bills(bills)) {
            r.error = "Could not update stock, and could not undo bill #" + std::to_string(bill_no) +
                      ". Check bills.dat before retrying.";
        } else {
            r.error = "Could not update stock. The sale was cancelled.";
        }
        r.lines.clear();
        return r;
    }
    r.ok = true;
    return r;
}

// ---------------------------------------------------------------------------
// Receipts
// ---------------------------------------------------------------------------
inline double bill_total(const std::vector<BillLine>& lines) {
    double t = 0;
    for (const auto& l : lines) t += l.line_total;
    return round2(t);
}

inline double bill_tax(const std::vector<BillLine>& lines) {
    double t = 0;
    for (const auto& l : lines) t += l.tax_amount;
    return round2(t);
}

// Plain-text receipt. tendered < 0 means "not recorded".
inline std::string format_receipt(const std::vector<BillLine>& lines, double tendered = -1) {
    std::ostringstream o;
    const std::string rule(44, '-');
    o << "============================================\n";
    o << "              SAHUJI CASHIER\n";
    o << "============================================\n";
    if (!lines.empty()) {
        const BillLine& h = lines.front();
        if (h.bill_no > 0) o << "Bill No : " << std::setw(6) << std::setfill('0') << h.bill_no << std::setfill(' ') << "\n";
        if (!h.timestamp.empty()) o << "Date    : " << h.timestamp << "\n";
        o << "Customer: " << h.customer_name;
        if (h.customer_id != GUEST_ID) o << " (ID " << h.customer_id << ")";
        o << "\n";
    }
    o << rule << "\n";
    o << std::left << std::setw(20) << "Item" << std::right << std::setw(6) << "Qty" << std::setw(9) << "Price"
      << std::setw(9) << "Total" << "\n";
    o << rule << "\n";
    for (const auto& l : lines) {
        std::string name = l.product_name.size() > 19 ? l.product_name.substr(0, 18) + "~" : l.product_name;
        o << std::left << std::setw(20) << name << std::right << std::setw(6) << qty_str(l.qty) << std::setw(9)
          << money(l.unit_price) << std::setw(9) << money(l.line_total) << "\n";
    }
    double total = bill_total(lines);
    o << rule << "\n";
    o << std::left << std::setw(35) << "Tax included" << std::right << std::setw(9) << money(bill_tax(lines)) << "\n";
    o << std::left << std::setw(35) << "TOTAL" << std::right << std::setw(9) << money(total) << "\n";
    if (tendered >= 0) {
        o << std::left << std::setw(35) << "Cash" << std::right << std::setw(9) << money(tendered) << "\n";
        o << std::left << std::setw(35) << "Change" << std::right << std::setw(9) << money(tendered - total) << "\n";
    }
    o << "============================================\n";
    o << "        Thank you for shopping with us!\n";
    return o.str();
}

// Path of receipts/bill-000123.txt in the data dir.
inline std::string receipt_path(const Store& store, int bill_no) {
    std::ostringstream name;
    name << "bill-" << std::setw(6) << std::setfill('0') << bill_no << ".txt";
    return (std::filesystem::path(store.dir()) / RECEIPT_DIR / name.str()).string();
}

// Writes the receipt file for a bill. Returns the path ("" on failure).
inline std::string save_receipt(const Store& store, const std::vector<BillLine>& lines, double tendered = -1) {
    if (lines.empty()) return "";
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(store.dir()) / RECEIPT_DIR, ec);
    std::string p = receipt_path(store, lines.front().bill_no);
    std::ofstream f(p, std::ios::trunc);
    if (!f) return "";
    f << format_receipt(lines, tendered);
    f.close();
    return f.fail() ? "" : p;
}

// Group bill lines into bills, in file order. Legacy (bill_no 0) lines are each their own bill.
inline std::vector<std::vector<BillLine>> group_bills(const std::vector<BillLine>& lines) {
    std::vector<std::vector<BillLine>> out;
    std::map<int, std::size_t> index;
    for (const auto& l : lines) {
        if (l.bill_no == 0) { out.push_back({l}); continue; }
        auto it = index.find(l.bill_no);
        if (it == index.end()) {
            index[l.bill_no] = out.size();
            out.push_back({l});
        } else {
            out[it->second].push_back(l);
        }
    }
    return out;
}

inline std::vector<BillLine> find_bill(const std::vector<BillLine>& lines, int bill_no) {
    std::vector<BillLine> out;
    for (const auto& l : lines)
        if (l.bill_no == bill_no && bill_no > 0) out.push_back(l);
    return out;
}

// ---------------------------------------------------------------------------
// Reports
// ---------------------------------------------------------------------------
struct ProductSales {
    int product_id = 0;
    std::string name;
    double qty = 0;
    double revenue = 0;
};

struct CustomerSpend {
    int customer_id = GUEST_ID;
    std::string name;
    int bills = 0;
    double spent = 0;
};

struct SalesReport {
    int bill_count = 0;
    double units = 0;
    double revenue = 0;
    double tax = 0;
    std::vector<ProductSales> by_product;   // sorted by revenue, desc
    std::vector<CustomerSpend> customers;   // registered customers only, sorted by spend, desc
};

// date_prefix filters by timestamp prefix, e.g. "2026-12" or "2026-12-01". Empty = all time.
// Legacy lines have no timestamp and are only included in all-time reports.
inline SalesReport sales_report(const std::vector<BillLine>& lines, const std::string& date_prefix = "") {
    SalesReport r;
    std::map<std::pair<int, std::string>, ProductSales> prod;  // keyed by ID + name: IDs can be reused
    std::map<int, CustomerSpend> cust;
    for (const auto& bill : group_bills(lines)) {
        const BillLine& h = bill.front();
        if (!date_prefix.empty() && h.timestamp.compare(0, date_prefix.size(), date_prefix) != 0) continue;
        r.bill_count++;
        double bt = 0;
        for (const auto& l : bill) {
            r.units += l.qty;
            r.revenue += l.line_total;
            r.tax += l.tax_amount;
            bt += l.line_total;
            auto& ps = prod[{l.product_id, l.product_name}];
            ps.product_id = l.product_id;
            ps.name = l.product_name;
            ps.qty += l.qty;
            ps.revenue += l.line_total;
        }
        if (h.customer_id != GUEST_ID) {
            auto& cs = cust[h.customer_id];
            cs.customer_id = h.customer_id;
            cs.name = h.customer_name;
            cs.bills++;
            cs.spent += bt;
        }
    }
    r.revenue = round2(r.revenue);
    r.tax = round2(r.tax);
    for (auto& kv : prod) { kv.second.revenue = round2(kv.second.revenue); r.by_product.push_back(kv.second); }
    for (auto& kv : cust) { kv.second.spent = round2(kv.second.spent); r.customers.push_back(kv.second); }
    std::stable_sort(r.by_product.begin(), r.by_product.end(),
                     [](const ProductSales& a, const ProductSales& b) { return a.revenue > b.revenue; });
    std::stable_sort(r.customers.begin(), r.customers.end(),
                     [](const CustomerSpend& a, const CustomerSpend& b) { return a.spent > b.spent; });
    return r;
}

inline std::vector<Product> low_stock(const std::vector<Product>& products, double threshold = LOW_STOCK_THRESHOLD) {
    std::vector<Product> out;
    for (const auto& p : products)
        if (p.low_stock(threshold)) out.push_back(p);
    std::stable_sort(out.begin(), out.end(), [](const Product& a, const Product& b) { return a.qty < b.qty; });
    return out;
}

// ---------------------------------------------------------------------------
// Admin password: SHA-256(salt_hex || password), stored as "salt_hex:hash_hex".
// Format is unchanged from earlier releases so existing adminpwd.dat files keep working.
// ---------------------------------------------------------------------------
inline std::string to_hex(const unsigned char* data, std::size_t n) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < n; ++i) oss << std::setw(2) << static_cast<int>(data[i]);
    return oss.str();
}

inline std::string sha256_hex(const std::string& data) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest);
    return to_hex(digest, SHA256_DIGEST_LENGTH);
}

// Returns "" if the OS CSPRNG fails; callers must refuse to store a password then.
inline std::string random_salt_hex() {
    unsigned char salt[ADMIN_SALT_BYTES];
    if (RAND_bytes(salt, static_cast<int>(ADMIN_SALT_BYTES)) != 1) return "";
    return to_hex(salt, ADMIN_SALT_BYTES);
}

inline std::string salted_password_hash(const std::string& salt_hex, const std::string& pwd) {
    return sha256_hex(salt_hex + pwd);
}

inline bool constant_time_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    volatile unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        diff = static_cast<unsigned char>(diff | (static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i])));
    return diff == 0;
}

inline bool load_admin_password_record(const Store& store, std::string& salt_hex, std::string& hash_hex) {
    std::ifstream f(store.path(ADMIN_PWD_FILE));
    std::string line;
    if (!f || !std::getline(f, line)) return false;
    line = trim(line);
    std::size_t sep = line.find(':');
    if (sep == std::string::npos) return false;
    std::string s = line.substr(0, sep), h = line.substr(sep + 1);
    if (s.size() != 2 * ADMIN_SALT_BYTES || h.size() != 2 * SHA256_DIGEST_LENGTH) return false;
    for (char c : s + h)
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    salt_hex = s;
    hash_hex = h;
    return true;
}

inline bool has_admin_password(const Store& store) {
    std::string s, h;
    return load_admin_password_record(store, s, h);
}

// adminpwd.dat exists but is not a valid record (damaged, or unreadable).
// First-time setup must not run then, or anyone could replace the password.
inline bool admin_password_record_damaged(const Store& store) {
    return std::filesystem::exists(store.path(ADMIN_PWD_FILE)) && !has_admin_password(store);
}

inline bool legacy_password_file_exists(const Store& store) {
    return std::filesystem::exists(store.path(LEGACY_PWD_FILE));
}

inline bool verify_admin_password(const Store& store, const std::string& pwd) {
    std::string salt_hex, hash_hex;
    if (!load_admin_password_record(store, salt_hex, hash_hex)) return false;
    return constant_time_equal(salted_password_hash(salt_hex, pwd), hash_hex);
}

inline bool set_admin_password(const Store& store, const std::string& pwd) {
    if (pwd.size() < ADMIN_MIN_PWD_LEN) return false;
    std::string salt_hex = random_salt_hex();
    if (salt_hex.empty()) return false;
    // Written to a temp file first, so a failed write keeps the old password.
    if (!Store::atomic_write(store.path(ADMIN_PWD_FILE), salt_hex + ':' + salted_password_hash(salt_hex, pwd) + '\n'))
        return false;
    std::remove(store.path(LEGACY_PWD_FILE).c_str());  // migration: drop the old plaintext file
    return true;
}

}  // namespace sahuji

#endif  // SAHUJI_CORE_HPP
