CC ?= cc
CFLAGS ?= -std=gnu11 -Wall -Wextra

.PHONY: test auth-server http-server email-limits chat-members pow-ddos

test: auth-server http-server email-limits chat-members pow-ddos

auth-server http-server:
	@mkdir -p tmp
	$(CC) $(CFLAGS) -I../$@/include -I../share/redis/include \
		redis_writes.c ../$@/src/storage/redis/redis_session.c \
		../$@/src/storage/redis/redis_verifycode.c -lcjson -o tmp/$@-redis-writes
	./tmp/$@-redis-writes

pow-ddos:
	@mkdir -p tmp
	$(CC) $(CFLAGS) -Istubs -I../auth-server/include -I../share/redis/include \
		pow_ddos.c ../share/middlewares/pow_ddos.c -o tmp/$@
	./tmp/$@

email-limits:
	@mkdir -p tmp
	$(CC) $(CFLAGS) -I../auth-server/include -I../share/redis/include \
		email_limits.c ../auth-server/src/storage/redis/redis_limits.c -o tmp/$@
	./tmp/$@

chat-members:
	@mkdir -p tmp
	$(CC) $(CFLAGS) -ffunction-sections -Wl,--gc-sections \
		-Istubs -I../http-server/include -I../share/postgres/include -I/usr/include/postgresql \
		chat_members.c ../http-server/src/storage/postgres/store/postgres_chats.c -o tmp/$@
	./tmp/$@
