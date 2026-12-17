# C++ unit tests for the device runtime.
# Run from the repo root: make -C src/tests run
CXX ?= g++
CXXFLAGS := -std=c++11 -DVUESP_LOG_LEVEL=3
INCLUDES := -I.. -I.

BYTECODE_SOURCES := \
	../runner/bytecode/BytecodeFormat.cpp \
	../runner/bytecode/BytecodeInstruction.cpp \
	../runner/bytecode/BytecodeVerifier.cpp \
	../runner/bytecode/VariablePool.cpp \
	../runner/bytecode/OpMath.cpp \
	../runner/bytecode/BytecodeVM.cpp

PACK_SOURCES := \
	../runner/bytecode/BytecodeFormat.cpp \
	../runner/bytecode/BytecodePack.cpp

DATA_SOURCES := ../data/DataRegistry.cpp

JSON_SOURCES := ../runner/bytecode/BytecodeJson.cpp

MODBUS_SOURCES := ../modbus/modbus_codec.cpp

CONFIG_FORMAT_SOURCES := ../config/ConfigFormat.cpp

AS_SOURCES := ../ir/ir_decode.cpp ../leds/color.cpp

AUDIO_SOURCES := ../audio/wav.cpp ../audio/pcm.cpp ../audio/audio_ring.cpp ../audio/mp3_source.cpp

BUILD := $(CXX) $(CXXFLAGS) $(INCLUDES)

all: test_bytecode test_bytecode_pack test_data test_bytecode_json test_modbus test_config_format test_as test_audio

test_bytecode: test_bytecode.cpp arduino_stub.cpp arduino_stub.h $(BYTECODE_SOURCES)
	$(BUILD) -o $@ test_bytecode.cpp arduino_stub.cpp $(BYTECODE_SOURCES)

test_bytecode_pack: test_bytecode_pack.cpp $(PACK_SOURCES)
	$(BUILD) -o $@ test_bytecode_pack.cpp $(PACK_SOURCES)

test_data: test_data.cpp $(DATA_SOURCES)
	$(BUILD) -o $@ test_data.cpp $(DATA_SOURCES)

test_bytecode_json: test_bytecode_json.cpp $(JSON_SOURCES)
	$(BUILD) -o $@ test_bytecode_json.cpp $(JSON_SOURCES)

test_modbus: test_modbus.cpp $(MODBUS_SOURCES)
	$(BUILD) -o $@ test_modbus.cpp $(MODBUS_SOURCES)

test_config_format: test_config_format.cpp $(CONFIG_FORMAT_SOURCES)
	$(BUILD) -o $@ test_config_format.cpp $(CONFIG_FORMAT_SOURCES)

test_as: test_as.cpp $(AS_SOURCES)
	$(BUILD) -o $@ test_as.cpp $(AS_SOURCES)

test_audio: test_audio.cpp $(AUDIO_SOURCES)
	$(BUILD) -o $@ test_audio.cpp $(AUDIO_SOURCES)

run: all
	./test_bytecode
	./test_bytecode_pack
	./test_data
	./test_bytecode_json
	./test_modbus
	./test_config_format
	./test_as
	./test_audio

clean:
	rm -f test_bytecode test_bytecode_pack test_data test_bytecode_json test_modbus test_config_format test_as test_audio

.PHONY: all run clean
