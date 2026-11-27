# Shops — Authoritative Purchase & Inventory Transactions

- Server-authoritative atomic transaction: checks shop open hours, player game-currency balance, and `UTricityInventoryComponent` free capacity BEFORE debiting currency and adding item (rolls back completely on any failure).
