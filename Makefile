# 3DS麻雀 - ホスト側ビルド (ロジック核のテストとシミュレーション)
# 3DS 実機向けビルドは app-3ds/ (devkitPro が必要) を参照。

CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2 -Icore

CORE    = core/mahjong.c core/game.c core/assist.c

all: test test_game test_simscore sim_cpu

test: tests/test_mahjong.c core/mahjong.c core/assist.c core/mahjong.h core/assist.h
	$(CC) $(CFLAGS) -o $@ tests/test_mahjong.c core/mahjong.c core/assist.c

test_game: tests/test_game.c $(CORE) core/mahjong.h core/game.h
	$(CC) $(CFLAGS) -o $@ tests/test_game.c $(CORE)

test_simscore: tests/test_simscore.c core/simscore.c core/mahjong.c core/simscore.h core/mahjong.h
	$(CC) $(CFLAGS) -o $@ tests/test_simscore.c core/simscore.c core/mahjong.c

sim_cpu: sim/sim.c core/mahjong.c core/mahjong.h
	$(CC) $(CFLAGS) -o $@ sim/sim.c core/mahjong.c

check: test test_game test_simscore sim_cpu
	./test
	./test_game
	./test_simscore
	./sim_cpu 200

clean:
	rm -f test test_game test_simscore sim_cpu

.PHONY: all check clean
