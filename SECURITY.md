# Security

- No network code: no sockets, nothing listens on any port. Processes talk only through local QNX message passing.
- No system(), popen() or shell execution in the C code.
- No secrets, keys or credentials in this repository.
- The user ids 1001-1005 are demo domains, not real accounts.
- The demo script reaches the test VM only through ssh on 127.0.0.1.
