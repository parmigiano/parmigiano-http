CC ?= cc
CFLAGS ?= -std=gnu11 -Wall -Wextra

.PHONY: test auth-server http-server

test: auth-server http-server

auth-server http-server:
	@mkdir -p tmp
	$(CC) $(CFLAGS) -I../$@/include -I../share/redis/include \
		redis_writes.c ../$@/src/storage/redis/redis_session.c \
		../$@/src/storage/redis/redis_verifycode.c -lcjson -o tmp/$@-redis-writes
	./tmp/$@-redis-writes
