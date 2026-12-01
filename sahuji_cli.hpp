// sahuji_cli.hpp - interactive menus for the SAHUJI Cashier app.
//
// The App reads from any std::istream and writes to any std::ostream, so the
// whole program can be driven by a script in tests (see tests/test_main.cpp).
#ifndef SAHUJI_CLI_HPP
#define SAHUJI_CLI_HPP

#include <iostream>

#include "sahuji_core.hpp"

namespace sahuji {

// Thrown when input ends (Ctrl+D / Ctrl+Z, or end of a piped script).
struct InputClosed {};

class App {
public:
    App(Store store, std::istream& in, std::ostream& out) : store_(std::move(store)), in_(in), out_(out) {}

    int run() {
        try {
            main_menu();
        } catch (const InputClosed&) {
            out_ << "\n\nInput closed.";
        }
        out_ << "\nThank you for using the app!\n";
        return 0;
    }

private:
    Store store_;
    std::istream& in_;
    std::ostream& out_;

    // ---------------------------------------------------------------- input
    std::string ask(const std::string& prompt) {
        out_ << prompt << std::flush;
        std::string line;
        if (!std::getline(in_, line)) throw InputClosed{};
        return trim(line);
    }

    static bool is_cancel(const std::string& s) { return s == "back" || s == "menu" || s == "exit"; }
    static bool is_yes(const std::string& s) { return s == "y" || s == "Y" || s == "yes"; }

    void pause() { ask("(Press Enter to continue...)"); }

    // Prompts until a valid value or a cancel word. Returns false on cancel.
    bool ask_int(const std::string& prompt, int& out, int min, int max) {
        while (true) {
            std::string s = ask(prompt);
            if (is_cancel(s)) return false;
            if (parse_int(s, out) && out >= min && out <= max) return true;
            out_ << "Please enter a whole number between " << min << " and " << max << ".\n";
        }
    }
    bool ask_double(const std::string& prompt, double& out, double min, double max) {
        while (true) {
            std::string s = ask(prompt);
            if (is_cancel(s)) return false;
            if (parse_double(s, out) && out >= min && out <= max) return true;
            if (max >= 1e12) out_ << "Please enter a number of at least " << min << ".\n";
            else out_ << "Please enter a number between " << min << " and " << max << ".\n";
        }
    }
    bool ask_text(const std::string& prompt, std::string& out) {
        while (true) {
            std::string s = ask(prompt);
            if (is_cancel(s)) return false;
            if (valid_text(s)) { out = s; return true; }
            out_ << "This field cannot be empty.\n";
        }
    }

    // --------------------------------------------------------------- output
    void print_products(const std::vector<Product>& products) {
        if (products.empty()) {
            out_ << "(no products yet)\n";
            return;
        }
        out_ << std::left << std::setw(8) << "ID" << std::setw(22) << "Name" << std::right << std::setw(9) << "Qty"
             << std::setw(11) << "MRP" << std::setw(12) << "Price" << "\n";
        out_ << std::string(62, '-') << "\n";
        for (const auto& p : products) {
            std::string name = p.name.size() > 21 ? p.name.substr(0, 20) + "~" : p.name;
            out_ << std::left << std::setw(8) << p.id << std::setw(22) << name << std::right << std::setw(9)
                 << qty_str(p.qty) << std::setw(11) << money(p.mrp) << std::setw(12) << money(p.selling_price());
            if (p.qty <= 0) out_ << "  OUT";
            else if (p.low_stock()) out_ << "  LOW";
            out_ << "\n";
        }
    }

    void print_cart(const Cart& cart) {
        if (cart.empty()) {
            out_ << "Cart is empty.\n";
            return;
        }
        out_ << "\n--- Cart ---\n";
        out_ << std::left << std::setw(8) << "ID" << std::setw(22) << "Item" << std::right << std::setw(8) << "Qty"
             << std::setw(10) << "Price" << std::setw(11) << "Total" << "\n";
        for (const auto& it : cart.items()) {
            out_ << std::left << std::setw(8) << it.product_id << std::setw(22) << it.name << std::right << std::setw(8)
                 << qty_str(it.qty) << std::setw(10) << money(it.unit_price) << std::setw(11) << money(it.line_total())
                 << "\n";
        }
        out_ << std::left << std::setw(48) << "Total (tax incl.)" << std::right << std::setw(11) << money(cart.total())
             << "\n";
    }

    // ------------------------------------------------------------ main menu
    void main_menu() {
        while (true) {
            out_ << "\n\t\t\t==============================";
            out_ << "\n\t\t\t   SAHUJI Cashier App";
            out_ << "\n\t\t\t==============================\n";
            out_ << "\n1. Customer ID (generate / look up)";
            out_ << "\n2. Admin";
            out_ << "\n3. User (shop & checkout)";
            out_ << "\n4. Exit";
            std::string input = ask("\n\nEnter your choice (or 'exit'): ");
            if (input == "exit" || input == "4") return;
            if (input == "1") customer_menu();
            else if (input == "2") admin_menu();
            else if (input == "3") user_menu();
            else out_ << "\nInvalid choice.";
        }
    }

    // -------------------------------------------------------- customer IDs
    void customer_menu() {
        while (true) {
            out_ << "\n--- Customer ID ---\n";
            std::vector<Customer> customers = store_.load_customers();
            std::string citizenship;
            if (!ask_text("Enter citizenship no. (or 'back'): ", citizenship)) return;
            int existing = find_customer_by_citizenship(customers, citizenship);
            if (existing >= 0) {
                const Customer& c = customers[existing];
                out_ << "Already registered: " << c.name << ", Customer ID " << c.id << "\n";
            } else {
                Customer c;
                c.citizenship = citizenship;
                if (!ask_text("Enter customer name: ", c.name)) return;
                if (!ask_int("Enter age: ", c.age, 1, 150)) return;
                c.id = new_customer_id(customers, default_rng());
                if (c.id == 0) {
                    out_ << "Error: all customer IDs are in use.\n";
                    return;
                }
                customers.push_back(c);
                if (!store_.save_customers(customers)) {
                    out_ << "Error: could not save customers file.\n";
                    return;
                }
                out_ << "\nCustomer ID generated: " << c.id << "\n";
            }
            if (!is_yes(ask("Register / look up another? (y/n): "))) return;
        }
    }

    // ---------------------------------------------------------------- admin
    std::string prompt_new_password() {
        while (true) {
            std::string np = ask("\nEnter new password (min " + std::to_string(ADMIN_MIN_PWD_LEN) +
                                 " chars, or 'back' to cancel): ");
            if (is_cancel(np)) return "";
            if (np.size() < ADMIN_MIN_PWD_LEN) {
                out_ << "Error: Password must be at least " << ADMIN_MIN_PWD_LEN << " characters.\n";
                continue;
            }
            std::string cp = ask("Confirm new password: ");
            if (is_cancel(cp)) return "";
            if (np != cp) {
                out_ << "Error: Passwords do not match. Please try again.\n";
                continue;
            }
            return np;
        }
    }

    // First run: no password record yet, so the admin must create one.
    bool ensure_admin_password() {
        if (has_admin_password(store_)) return true;
        if (admin_password_record_damaged(store_)) {
            out_ << "\nError: " << store_.path(ADMIN_PWD_FILE) << " is damaged or unreadable.\n"
                 << "Restore it from a backup, or delete it to set a new admin password.\n";
            return false;
        }
        if (legacy_password_file_exists(store_)) {
            out_ << "\nNote: an old plaintext password file (" << LEGACY_PWD_FILE
                 << ") was found and will no longer be used.\nPasswords are now stored only as salted hashes.\n";
        }
        out_ << "\n--- First-time setup: create an admin password ---";
        while (true) {
            std::string pwd = prompt_new_password();
            if (pwd.empty()) {
                if (!is_yes(ask("Admin setup is required to use this menu. Try again? (y/n): "))) return false;
                continue;
            }
            if (set_admin_password(store_, pwd)) {
                out_ << "Success: Admin password created and stored as a salted hash.\n";
                return true;
            }
            out_ << "Error: Failed to save the password. Check file permissions and try again.\n";
        }
    }

    bool admin_login() {
        if (!ensure_admin_password()) {
            out_ << "\nAdmin access denied.\n";
            return false;
        }
        for (int tries = 3; tries > 0; --tries) {
            std::string input = ask("\nEnter admin password (or 'back'): ");
            if (is_cancel(input)) return false;
            if (verify_admin_password(store_, input)) return true;
            out_ << "Incorrect password. Attempts left: " << tries - 1 << "\n";
        }
        return false;
    }

    void admin_menu() {
        if (!admin_login()) return;
        for (const std::string& file : {PRODUCT_FILE, CUSTOMER_FILE, BILL_FILE}) {
            std::size_t bad = store_.unreadable_lines(file);
            if (bad > 0)
                out_ << "\n! " << file << " has " << bad << " line(s) that could not be read. They are kept "
                     << "in the file but ignored; please check them.\n";
        }
        size_t low = low_stock(store_.load_products()).size();
        if (low > 0) out_ << "\n! " << low << " product(s) are low on stock. See option 10.\n";
        while (true) {
            out_ << "\n--- Admin Menu ---";
            out_ << "\n 1. Add Product";
            out_ << "\n 2. View Product Details";
            out_ << "\n 3. View All Products";
            out_ << "\n 4. Edit Product";
            out_ << "\n 5. Delete Product";
            out_ << "\n 6. Refill Product Stock";
            out_ << "\n 7. View Bills";
            out_ << "\n 8. Change Admin Password";
            out_ << "\n 9. Sales Report";
            out_ << "\n10. Low-Stock Alerts";
            out_ << "\n11. Customers & Top Customer";
            out_ << "\n12. Reprint / Export Receipt";
            out_ << "\n 0. Back to Main Menu";
            std::string input = ask("\nEnter your choice: ");
            if (is_cancel(input) || input == "0") return;
            if (input == "1") add_product();
            else if (input == "2") view_product();
            else if (input == "3") { out_ << "\n--- All Products ---\n"; print_products(store_.load_products()); pause(); }
            else if (input == "4") edit_product();
            else if (input == "5") delete_product();
            else if (input == "6") refill_product();
            else if (input == "7") view_bills();
            else if (input == "8") change_password();
            else if (input == "9") show_sales_report();
            else if (input == "10") show_low_stock();
            else if (input == "11") show_customers();
            else if (input == "12") reprint_receipt();
            else out_ << "Invalid choice.\n";
        }
    }

    // Asks for an existing product ID. Returns the index, or -1 on cancel / not found.
    int pick_product(const std::vector<Product>& products, const std::string& prompt) {
        int id = 0;
        if (!ask_int(prompt, id, 1, INT32_MAX)) return -1;
        int idx = find_product(products, id);
        if (idx < 0) out_ << "Product not found.\n";
        return idx;
    }

    void add_product() {
        std::vector<Product> products = store_.load_products();
        Product p;
        while (true) {
            if (!ask_int("Enter product ID: ", p.id, 1, INT32_MAX)) return;
            if (find_product(products, p.id) < 0) break;
            out_ << "A product with ID " << p.id << " already exists. Use Edit or Refill instead.\n";
        }
        if (!ask_text("Enter product name: ", p.name)) return;
        if (!ask_text("Enter manufacturing date (dd-mm-yy): ", p.mfg_date)) return;
        if (!ask_double("Enter cost price: ", p.cost_price, 0, 1e15)) return;
        if (!ask_double("Enter MRP: ", p.mrp, 0, 1e15)) return;
        if (!ask_double("Enter quantity: ", p.qty, 0, 1e15)) return;
        if (!ask_double("Enter tax %: ", p.tax, 0, 100)) return;
        if (!ask_double("Enter discount %: ", p.discount, 0, 100)) return;
        if (p.mrp < p.cost_price) out_ << "Warning: MRP is below cost price.\n";
        products.push_back(p);
        if (store_.save_products(products)) out_ << "Product added! Selling price: " << money(p.selling_price()) << "\n";
        else out_ << "Error: could not save products file.\n";
    }

    void view_product() {
        std::vector<Product> products = store_.load_products();
        int idx = pick_product(products, "Enter product ID: ");
        if (idx < 0) return;
        const Product& p = products[idx];
        out_ << "\nID: " << p.id << "\nName: " << p.name << "\nMfg Date: " << p.mfg_date
             << "\nCost Price: " << money(p.cost_price) << "\nMRP: " << money(p.mrp) << "\nQty: " << qty_str(p.qty)
             << (p.low_stock() ? " (LOW STOCK)" : "") << "\nTax: " << num(p.tax) << "%\nDiscount: " << num(p.discount)
             << "%\nSelling Price: " << money(p.selling_price()) << "\n";
        pause();
    }

    // Optional edit of a numeric field: blank keeps the current value.
    // Optional edit of a numeric field: blank keeps the current value.
    // Returns false if the user typed a cancel word.
    bool edit_number(const std::string& label, double& field, double min, double max) {
        while (true) {
            std::string s = ask("Enter new " + label + " [" + num(field) + "] (blank to keep): ");
            if (s.empty()) return true;
            if (is_cancel(s)) return false;
            double v = 0;
            if (parse_double(s, v) && v >= min && v <= max) { field = v; return true; }
            if (max >= 1e12) out_ << "Invalid value. Enter a number of at least " << num(min) << ".\n";
            else out_ << "Invalid value. Enter a number between " << num(min) << " and " << num(max) << ".\n";
        }
    }

    void edit_product() {
        std::vector<Product> products = store_.load_products();
        int idx = pick_product(products, "Enter product ID to edit: ");
        if (idx < 0) return;
        Product p = products[idx];
        auto cancelled = [&]() { out_ << "Edit cancelled. Nothing saved.\n"; };
        std::string s = ask("Enter new name [" + p.name + "] (blank to keep): ");
        if (is_cancel(s)) return cancelled();
        if (!s.empty()) p.name = s;
        s = ask("Enter new mfg date [" + p.mfg_date + "] (blank to keep): ");
        if (is_cancel(s)) return cancelled();
        if (!s.empty()) p.mfg_date = s;
        if (!edit_number("cost price", p.cost_price, 0, 1e15) || !edit_number("MRP", p.mrp, 0, 1e15) ||
            !edit_number("quantity", p.qty, 0, 1e15) || !edit_number("tax %", p.tax, 0, 100) ||
            !edit_number("discount %", p.discount, 0, 100))
            return cancelled();
        std::string err = validate_product(p);
        if (!err.empty()) { out_ << "Error: " << err << " Nothing saved.\n"; return; }
        products[idx] = p;
        if (store_.save_products(products)) out_ << "Product updated! Selling price: " << money(p.selling_price()) << "\n";
        else out_ << "Error: could not save products file.\n";
    }

    void delete_product() {
        std::vector<Product> products = store_.load_products();
        int idx = pick_product(products, "Enter product ID to delete: ");
        if (idx < 0) return;
        if (!is_yes(ask("Delete '" + products[idx].name + "'? (y/n): "))) { out_ << "Cancelled.\n"; return; }
        products.erase(products.begin() + idx);
        if (store_.save_products(products)) out_ << "Product deleted!\n";
        else out_ << "Error: could not save products file.\n";
    }

    void refill_product() {
        std::vector<Product> products = store_.load_products();
        int idx = pick_product(products, "Enter product ID to refill: ");
        if (idx < 0) return;
        double add = 0;
        if (!ask_double("Enter quantity to add: ", add, 0.001, 1e15)) return;
        products[idx].qty += add;
        if (store_.save_products(products))
            out_ << "Stock refilled! " << products[idx].name << " now has " << qty_str(products[idx].qty) << ".\n";
        else out_ << "Error: could not save products file.\n";
    }

    void view_bills() {
        auto bills = group_bills(store_.load_bills());
        out_ << "\n--- Bills ---\n";
        if (bills.empty()) out_ << "(no bills yet)\n";
        for (const auto& bill : bills) {
            const BillLine& h = bill.front();
            if (h.bill_no > 0) out_ << "Bill #" << h.bill_no << "  " << h.timestamp << "\n";
            else out_ << "Bill (legacy record)\n";
            out_ << "Customer: " << h.customer_name;
            if (h.customer_id != GUEST_ID) out_ << " (ID: " << h.customer_id << ")";
            out_ << "\n";
            for (const auto& l : bill)
                out_ << "  " << l.product_name << " (ID: " << l.product_id << ")  " << qty_str(l.qty) << " x "
                     << money(l.unit_price) << " = " << money(l.line_total) << "\n";
            out_ << "Total: " << money(bill_total(bill)) << "\n---\n";
        }
        pause();
    }

    void change_password() {
        std::string np = prompt_new_password();
        if (np.empty()) return;
        if (set_admin_password(store_, np)) out_ << "Success: Admin password has been changed successfully!\n";
        else out_ << "Error: Failed to save the new password. Please check file permissions and try again.\n";
    }

    void show_sales_report() {
        std::string period;
        while (true) {
            period = ask("Period: blank = all time, 'today', YYYY-MM or YYYY-MM-DD: ");
            if (is_cancel(period)) return;
            if (period == "today") period = timestamp_now().substr(0, 10);
            if (valid_period(period)) break;
            out_ << "Please use YYYY-MM (e.g. 2026-12) or YYYY-MM-DD (e.g. 2026-12-01).\n";
        }
        SalesReport r = sales_report(store_.load_bills(), period);
        out_ << "\n--- Sales Report (" << (period.empty() ? "all time" : period) << ") ---\n";
        out_ << "Bills       : " << r.bill_count << "\n";
        out_ << "Units sold  : " << qty_str(r.units) << "\n";
        out_ << "Revenue     : " << money(r.revenue) << "\n";
        out_ << "Tax incl.   : " << money(r.tax) << "\n";
        if (r.bill_count > 0) out_ << "Avg. bill   : " << money(r.revenue / r.bill_count) << "\n";
        if (!r.by_product.empty()) {
            out_ << "\nTop products:\n";
            out_ << std::left << std::setw(8) << "ID" << std::setw(22) << "Name" << std::right << std::setw(9) << "Units"
                 << std::setw(12) << "Revenue" << "\n";
            for (std::size_t i = 0; i < r.by_product.size() && i < 10; ++i) {
                const auto& ps = r.by_product[i];
                out_ << std::left << std::setw(8) << ps.product_id << std::setw(22) << ps.name << std::right
                     << std::setw(9) << qty_str(ps.qty) << std::setw(12) << money(ps.revenue) << "\n";
            }
        }
        pause();
    }

    void show_low_stock() {
        auto low = low_stock(store_.load_products());
        out_ << "\n--- Low-Stock Alerts (qty <= " << qty_str(LOW_STOCK_THRESHOLD) << ") ---\n";
        if (low.empty()) out_ << "All products are well stocked.\n";
        else print_products(low);
        pause();
    }

    void show_customers() {
        std::vector<Customer> customers = store_.load_customers();
        SalesReport r = sales_report(store_.load_bills());
        std::map<int, CustomerSpend> spend;
        for (const auto& c : r.customers) spend[c.customer_id] = c;
        out_ << "\n--- Customers ---\n";
        if (customers.empty()) out_ << "(no registered customers)\n";
        else {
            out_ << std::left << std::setw(8) << "ID" << std::setw(22) << "Name" << std::setw(16) << "Citizenship"
                 << std::right << std::setw(6) << "Bills" << std::setw(12) << "Spent" << "\n";
            for (const auto& c : customers) {
                const CustomerSpend& s = spend[c.id];
                out_ << std::left << std::setw(8) << c.id << std::setw(22) << c.name << std::setw(16) << c.citizenship
                     << std::right << std::setw(6) << s.bills << std::setw(12) << money(s.spent) << "\n";
            }
        }
        if (!r.customers.empty()) {
            const auto& top = r.customers.front();
            out_ << "\nTop customer (gift hamper): " << top.name << " (ID " << top.customer_id << "), "
                 << top.bills << " bill(s), " << money(top.spent) << " spent\n";
        }
        pause();
    }

    void reprint_receipt() {
        int no = 0;
        if (!ask_int("Enter bill number: ", no, 1, INT32_MAX)) return;
        auto lines = find_bill(store_.load_bills(), no);
        if (lines.empty()) { out_ << "Bill not found.\n"; return; }
        // Prefer the receipt saved at checkout: it also has the cash and change.
        std::string path = receipt_path(store_, no);
        std::ifstream saved(path);
        if (std::filesystem::exists(path) && !saved) {
            out_ << "Error: " << path << " exists but cannot be read; it was not overwritten.\n";
        } else if (saved) {
            std::stringstream ss;
            ss << saved.rdbuf();
            out_ << "\n" << ss.str() << "(Saved receipt: " << path << ")\n";
        } else {
            out_ << "\n" << format_receipt(lines);
            path = save_receipt(store_, lines);
            if (!path.empty()) out_ << "Receipt saved to " << path << "\n";
        }
        pause();
    }

    // ----------------------------------------------------------------- user
    void user_menu() {
        std::vector<Customer> customers = store_.load_customers();
        int customer_id = GUEST_ID;
        std::string customer_name = "Guest";
        if (is_yes(ask("\nDo you have a customer ID? (y/n): "))) {
            int id = 0;
            if (!ask_int("Enter your customer ID: ", id, CUSTOMER_ID_MIN, CUSTOMER_ID_MAX)) return;
            int idx = find_customer(customers, id);
            if (idx < 0) { out_ << "Customer not found. Register first from the main menu.\n"; return; }
            customer_id = id;
            customer_name = customers[idx].name;
            out_ << "Welcome, " << customer_name << "!\n";
        }
        Cart cart;
        while (true) {
            std::vector<Product> products = store_.load_products();
            out_ << "\n--- Products ---\n";
            print_products(products);
            if (!cart.empty()) out_ << "\nCart: " << cart.items().size() << " item(s), total " << money(cart.total()) << "\n";
            std::string input = ask("\nEnter product ID to add, 'cart', 'remove', 'checkout' or 'back': ");
            if (is_cancel(input)) {
                if (cart.empty() || is_yes(ask("Discard the cart? (y/n): "))) return;
                continue;
            }
            if (input == "cart") { print_cart(cart); continue; }
            if (input == "remove") {
                print_cart(cart);
                int id = 0;
                if (cart.empty() || !ask_int("Product ID to remove: ", id, 1, INT32_MAX)) continue;
                out_ << (cart.remove(id) ? "Removed.\n" : "That product is not in the cart.\n");
                continue;
            }
            if (input == "checkout") {
                if (do_checkout(cart, customer_id, customer_name)) return;
                continue;
            }
            int pid = 0;
            if (!parse_int(input, pid)) { out_ << "Invalid choice.\n"; continue; }
            int idx = find_product(products, pid);
            if (idx < 0) { out_ << "Product not found.\n"; continue; }
            double qty = 0;
            if (!ask_double("Enter quantity to buy: ", qty, 0.001, 1e15)) continue;
            qty = std::round(qty * 1000.0) / 1000.0;  // same 3-decimal precision as shown
            std::string err = cart.add(products[idx], qty);
            if (!err.empty()) out_ << err << "\n";
            else out_ << "Added " << qty_str(qty) << " x " << products[idx].name << ".\n";
        }
    }

    // Returns true when the sale completed.
    bool do_checkout(Cart& cart, int customer_id, const std::string& customer_name) {
        if (cart.empty()) { out_ << "Cart is empty.\n"; return false; }
        print_cart(cart);
        double total = cart.total();
        double tendered = total;
        while (true) {
            std::string s = ask("Cash received (blank = exact amount, 'back' to keep shopping): ");
            if (is_cancel(s)) return false;
            if (s.empty()) { tendered = total; break; }
            if (parse_double(s, tendered) && tendered <= 1e12 && round2(tendered) >= total) break;
            out_ << "Amount must be at least " << money(total) << ".\n";
        }
        CheckoutResult r = checkout(store_, cart, customer_id, customer_name);
        if (!r.ok) { out_ << "Checkout failed: " << r.error << "\n"; return false; }
        out_ << "\nPurchase successful!\n\n" << format_receipt(r.lines, tendered);
        std::string path = save_receipt(store_, r.lines, tendered);
        if (!path.empty()) out_ << "Receipt saved to " << path << "\n";
        else out_ << "Warning: the sale is recorded, but the receipt file could not be saved. "
                     "Reprint it later from Admin > 12.\n";
        cart.clear();
        return true;
    }
};

}  // namespace sahuji

#endif  // SAHUJI_CLI_HPP
