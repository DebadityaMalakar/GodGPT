CXX      := clang++
CXXFLAGS := -std=c++17 -O2 -Wall \
             -D_WIN32_WINNT=0x0601
LDFLAGS  := -lwinhttp -lws2_32

SRC := src/main.cpp \
       src/http_client.cpp \
       src/prompt_builder.cpp \
       src/history_manager.cpp \
       src/live_server.cpp \
       src/code_extractor.cpp \
       src/surface_writer.cpp \
       src/logger.cpp \
       src/surface_summarizer.cpp \
       src/session_resume.cpp

OUT := godgpt.exe

$(OUT): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(OUT) $(LDFLAGS)

clean:
	del /Q $(OUT) 2>NUL || true

.PHONY: clean
