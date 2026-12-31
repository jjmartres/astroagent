# Builds Astroagent-pxm.dylib (macOS arm64) against the PCL built in sdk/ (see docs/BUILD.md).
# Flags follow PixInsight's MakefileGenerator 1.160 for a module, with the Command Line Tools SDK.
SDKROOT ?= /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
PCL     := sdk
OUT     := build/Astroagent-pxm.dylib
SRC     := $(wildcard src/*.cpp)
OBJ     := $(patsubst src/%.cpp,build/%.o,$(SRC))

CXXFLAGS := -c -pipe -pthread -arch arm64 -fPIC -isysroot $(SDKROOT) -mmacosx-version-min=14 -D_REENTRANT -D__PCL_MACOSX \
  -I"$(PCL)/include" -I"$(PCL)/src/3rdparty" -Ibuild -O3 -ffunction-sections -fdata-sections -ffast-math -ffp-contract=on \
  -fno-finite-math-only -fvisibility=hidden -fvisibility-inlines-hidden -std=c++20 -stdlib=libc++ \
  -Wall -Wno-parentheses -Wno-missing-braces -Wno-extern-c-compat -MMD -MP
LDFLAGS := -arch arm64 -pthread -headerpad_max_install_names -Wl,-syslibroot,$(SDKROOT) -mmacosx-version-min=14 \
  -stdlib=libc++ -Wl,-dead_strip -dynamiclib -install_name @executable_path/Astroagent-pxm.dylib \
  -L"$(PCL)/lib" -framework AppKit -framework ApplicationServices \
  -lpthread -lPCL-pxi -llz4-pxi -lzstd-pxi -lzlib-pxi -llcms-pxi

all: $(OUT)

$(OUT): $(OBJ)
	clang++ $(LDFLAGS) -o $@ $(OBJ)

# tools/tools.js, embedded as a raw string literal.
build/ToolsJS.h: tools/tools.js
	@mkdir -p build
	{ printf 'static const char* TOOLS_JS = R"TOOLSJS('; cat $<; printf ')TOOLSJS";\n'; } > $@

# The processing guide (get_guide): the panel's workflow, then the topics in guide/topics (nebulis.md is the Nebulis
# topic).
GUIDES  := guide/workflow.md $(sort $(wildcard guide/topics/*.md))
build/Guide.h: $(GUIDES)
	@mkdir -p build
	{ printf 'struct GuideTopic { const char* topic; const char* text; };\nstatic const GuideTopic GUIDES[] = {\n'; \
	  for f in $(GUIDES); do t=$$(basename $$f .md); \
	    printf '{ "%s", R"GUIDE(' "$$t"; cat "$$f"; printf ')GUIDE" },\n'; done; printf '};\n'; } > $@

# The PJSR libraries the tools run on (and run_pjsr may include): lib/astro-helpers.js and lib/nebulis-io.js.
build/LibsJS.h: lib/astro-helpers.js lib/nebulis-io.js
	@mkdir -p build
	{ printf 'static const char* ASTRO_HELPERS_JS = R"LIBJS('; cat lib/astro-helpers.js; printf ')LIBJS";\n'; \
	  printf 'static const char* NEBULIS_IO_JS = R"LIBJS('; cat lib/nebulis-io.js; printf ')LIBJS";\n'; } > $@

build/AstroagentInterface.o: build/ToolsJS.h build/Guide.h build/LibsJS.h
build/AstroagentModule.o build/AstroagentInterface.o: src/Version.h

build/%.o: src/%.cpp
	@mkdir -p build
	clang++ $(CXXFLAGS) -MF"$(@:%.o=%.d)" -o $@ $<

clean:
	rm -rf build

-include $(OBJ:.o=.d)
.PHONY: all clean

# Command-line test of the ACP client and MCP server against a real agent (no PixInsight needed).
jobs-test: build/mcp_jobs_test
	./build/mcp_jobs_test
build/mcp_jobs_test: test/mcp_jobs_test.cpp src/McpServer.cpp src/McpServer.h src/MiniJSON.h src/WbppTool.cpp src/WbppTool.h src/ProjectState.cpp src/ProjectState.h src/ProjectDoc.cpp src/ProjectDoc.h src/WorkspaceTidy.h src/AgentConfig.h src/ZipWriter.cpp src/ZipWriter.h
	@mkdir -p build
	clang++ -std=c++20 -O1 -Wall -pthread -o build/mcp_jobs_test test/mcp_jobs_test.cpp src/McpServer.cpp src/WbppTool.cpp src/ProjectState.cpp src/ProjectDoc.cpp src/ZipWriter.cpp

# tools.js's Nebulis tools against a fake connector (Node, no PixInsight).
tools-test:
	node test/tools_nebulis_test.js
	node test/tools_colour_test.js

# Every test that runs without PixInsight.
test: jobs-test tools-test
.PHONY: jobs-test tools-test test

harness: build/acp_harness
build/acp_harness: test/acp_harness.cpp src/AcpClient.cpp src/McpServer.cpp src/AcpClient.h src/McpServer.h src/MiniJSON.h
	@mkdir -p build
	clang++ -std=c++20 -O1 -Wall -pthread -o $@ test/acp_harness.cpp src/AcpClient.cpp src/McpServer.cpp
.PHONY: harness
