# Network — Player Identity & Accounts

- Stable UUID player IDs (`plr_<uuid>`), unique handles, bcrypt/PBKDF2 password hashes (or dev token login), short-lived HMAC-SHA256 JWT access tokens (`15 min`) + revocable refresh tokens (`7 days`) stored hashed in PostgreSQL.
