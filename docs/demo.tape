# SAHUJI Cashier - scripted walkthrough (https://github.com/charmbracelet/vhs)
#
# Re-record from the repository root after building:
#   cmake -B build && cmake --build build
#   vhs docs/demo.tape
#
# Produces docs/demo.mp4 (attached to the GitHub release) and the PNGs in
# docs/screenshots/. The README GIF is made from the MP4 with docs/make-gif.sh.

Output docs/demo.mp4

Set Shell bash
Set FontSize 16
Set Width 1240
Set Height 940
Set Padding 24
Set Framerate 24
Set TypingSpeed 45ms
Set Theme "Catppuccin Mocha"
Set WindowBar Colorful

# Fresh, empty shop in a temp folder. One customer is pre-registered so the
# demo can show both "register" and "look up".
Hide
Type `alias sahuji="$PWD/build/sahuji"; cd "$(mktemp -d)"; export PS1='\[\e[32m\]shop\[\e[0m\] $ '; printf 'Hari Sharma,CIT-77,41,4821\n' > customers.dat; clear`
Enter
Sleep 500ms
Show

# --- Launch -------------------------------------------------------------------
Type "sahuji"
Sleep 400ms
Enter
Sleep 1.5s
Screenshot docs/screenshots/01-main-menu.png
Sleep 1s

# --- Admin: first-run password, add products ----------------------------------
Type "2"
Enter
Sleep 800ms
Type "shopkeeper1"
Enter
Type "shopkeeper1"
Enter
Sleep 800ms
Type "shopkeeper1"
Enter
Sleep 1s

Type "1"
Enter
Type "101"
Enter
Type "Wai Wai Noodles"
Enter
Type "01-11-26"
Enter
Type "15"
Enter
Type "20"
Enter
Type "60"
Enter
Type "13"
Enter
Type "0"
Enter
Sleep 1s

Type "1"
Enter
Type "102"
Enter
Type "DDC Milk 1L"
Enter
Type "28-11-26"
Enter
Type "70"
Enter
Type "90"
Enter
Type "3"
Enter
Type "0"
Enter
Type "0"
Enter
Sleep 1s

Type "1"
Enter
Type "103"
Enter
Type "Lux Soap"
Enter
Type "01-10-26"
Enter
Type "40"
Enter
Type "55"
Enter
Type "24"
Enter
Type "13"
Enter
Type "0"
Enter
Sleep 1s

# --- Admin: edit a product (soap goes on 10% discount) -------------------------
Type "4"
Enter
Type "103"
Enter
Sleep 500ms
Enter
Enter
Enter
Enter
Enter
Enter
Sleep 300ms
Type "10"
Enter
Sleep 1.5s
Screenshot docs/screenshots/05-edit-product.png
Sleep 1s

Type "3"
Enter
Sleep 2s
Enter
Type "0"
Enter
Sleep 1s

# --- Customers: register a new one, look up an existing one --------------------
Type "1"
Enter
Type "CIT-912"
Enter
Type "Sita Rai"
Enter
Type "29"
Enter
Sleep 1s
Type "y"
Enter
Type "CIT-77"
Enter
Sleep 1.5s
Type "n"
Enter
Sleep 800ms

# --- Sell via the cart ----------------------------------------------------------
Type "3"
Enter
Type "y"
Enter
Type "4821"
Enter
Sleep 1s
Type "101"
Enter
Type "5"
Enter
Sleep 600ms
Type "103"
Enter
Type "2"
Enter
Sleep 600ms
Type "102"
Enter
Type "1"
Enter
Sleep 600ms
Type "cart"
Enter
Sleep 1.5s
Type "checkout"
Enter
Sleep 1s
Type "500"
Sleep 500ms
Enter
Sleep 2.5s
Screenshot docs/screenshots/02-checkout-receipt.png
Sleep 1s

# --- Admin reports ----------------------------------------------------------------
Type "2"
Enter
Type "shopkeeper1"
Enter
Sleep 1s
Type "9"
Enter
Sleep 500ms
Enter
Sleep 2s
Screenshot docs/screenshots/04-sales-report.png
Sleep 1s
Enter
Type "10"
Enter
Sleep 2s
Screenshot docs/screenshots/06-low-stock.png
Sleep 1s
Enter
Type "11"
Enter
Sleep 2s
Screenshot docs/screenshots/07-customers.png
Sleep 1s
Enter
Type "0"
Enter
Sleep 500ms
Type "4"
Enter
Sleep 1s

# --- The receipt saved at checkout ------------------------------------------------
Type "clear; ls receipts/ && cat receipts/bill-000001.txt"
Enter
Sleep 2.5s
Screenshot docs/screenshots/03-saved-receipt.png
Sleep 1s
