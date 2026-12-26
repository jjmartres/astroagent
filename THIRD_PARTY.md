# Third-party code in the Astroagent module

## pixinsight-connector

`tools/tools.js` ports tools from [pixinsight-connector](https://github.com/mxcoppell/pixinsight-connector)
2.5.6 (src/tools/images.mjs, preview.mjs, tone.mjs, compare.mjs, api.mjs).

    MIT License

    Copyright (c) 2026 Min Xie
    Portions copyright (c) 2026 Alain Escaffre (original pixinsight-mcp, https://github.com/aescaffre/pixinsight-mcp)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## cpp-httplib

`src/3rdparty/httplib.h`, [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.72.0, MIT License,
Copyright (c) 2026 Yuji Hirose (`src/3rdparty/httplib.LICENSE`).

`src/WbppTool.cpp` ports `run_wbpp` and `wbpp_status` from the same project (src/tools/wbpp.mjs, 2.5.6), under the
licence above.
