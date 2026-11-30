CXX      := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -pthread
LDFLAGS  := -pthread

TARGET    := peerProcess
BUILD_DIR := build
SRCS      := $(patsubst ./%,%,$(shell find . -name '*.cpp' -not -path './.git/*' -not -path './$(BUILD_DIR)/*'))
INC_DIRS  := $(sort $(patsubst ./%,%,$(shell find . -name '*.h' -not -path './.git/*' -not -path './$(BUILD_DIR)/*' -exec dirname {} \;)))
OBJS      := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(SRCS))
CXXFLAGS  += $(addprefix -I,$(INC_DIRS))

.PHONY: all clean distclean flags

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) $^ -o $@

# -MMD -MP: track header dependencies so editing a .h rebuilds what uses it
$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(OBJS:.o=.d)

flags:
	@printf '%s\n' -xc++ -std=c++20 -Wall -Wextra -pthread $(addprefix -I,$(INC_DIRS)) > compile_flags.txt
	@cat compile_flags.txt

# Remove object files only (keeps the executable)
clean:
	rm -rf $(BUILD_DIR)

# Remove object files and the executable
distclean: clean
	rm -f $(TARGET)
