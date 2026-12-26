# Host unit tests for the LED button game table firmware logic. Native g++, no board.
# make -C firmware/host-tests              (build output in ./build unless BUILD=<dir> is given)
BUILD ?= build
CXX ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -Werror -O1 -I../led_button_game_table

all: $(BUILD)/test_game_logic
	$(BUILD)/test_game_logic

$(BUILD)/test_game_logic: test_game_logic.cpp ../led_button_game_table/game_logic.h ../led_button_game_table/config.h ../led_button_game_table/pins.h
	mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_game_logic.cpp

clean:
	rm -f $(BUILD)/test_game_logic

.PHONY: all clean
