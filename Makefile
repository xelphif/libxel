# make        build and run the vec specification
# make san    the same, under ASan and UBSan
# make clean  remove bin/
#
# Pass arguments to the specification with ARGS:
#   make san ARGS='push_pop -t 1000'

CC     ?= cc
CSTD   ?= -std=gnu23
CFLAGS ?= -O2 -g -Wall -Wextra
SAN    := -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
          -fno-omit-frame-pointer

SRC := test/vec_spec.c test/invar.c vec/vec.c
HDR := test/invar.h vec/vec.h

test: bin/vec
	./$< $(ARGS)

san: bin/vec-san
	./$< $(ARGS)

bin/vec-san: CFLAGS += $(SAN)

bin/vec bin/vec-san: $(SRC) $(HDR) Makefile
	@mkdir -p bin
	$(CC) $(CSTD) $(CFLAGS) -Itest -Ivec $(SRC) -o $@

clean:
	rm -rf bin

.PHONY: test san clean
