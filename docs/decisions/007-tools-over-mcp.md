# 007: Let the renderer get its tools from an MCP server

**Decision.** In Milestone 7, the renderer gains a second way to reach the tools a generated panel calls: besides a table of C++ functions written by the host, it can take its tools from an MCP server (Model Context Protocol, a standard way for a program to offer named tools that other programs can list and call).

**Why this came up.** Tarik asked whether a JUCE MCP server could work with the renderer. The OpenUI spec (language.md, section 6.4) says a host "supplies tools as a map of async functions keyed by name, or as an MCP client." Today the renderer only supports the first. Spec coverage is one of the three judging scores, so an option the spec names and we skip is a visible gap. The stakes in the other direction: a second tool path is more code to test, and a slow or broken MCP server must never freeze the panel or the audio.

**Options.**
1. **Add an MCP tool provider in Milestone 7 (chosen).** A provider that connects to an MCP server, lists its tools, and routes each `Query` and `Mutation` call to it, plugged in through the same tool-provider interface Sixteen's own tools use (R7). Cost: an MCP client in C++ with no dependency beyond JUCE, its own tests, and one more thing to explain in the README.
2. **Keep the function table only.** Cost: nothing to build, but the spec's second option stays unsupported.
3. **Build an MCP server that lets an AI agent drive and inspect the renderer** (open the preview app, stream a program, read the control tree, take screenshots). Cost: a developer tool that judges do not score; the render tests and the preview app already cover that need.

**What we chose and why.** Option 1. Claude recommended it and Tarik chose it on December 12, 2026. It closes a gap the spec names, it reuses the tool-provider interface rather than adding a new one, and it fits beside the rest of the tool work in Milestone 7. Option 3 was set aside. Tarik also chose not to install the community JUCE docs MCP server (josmithiii/mcp-servers-jos), because reading the exact JUCE 9.0.7 headers already answers API questions for our version.

**What we gave up.** Time in Milestone 7, the busiest milestone. A network or process dependency in the tool path: an MCP server can be slow, crash, or return tools the panel did not expect, and each of those needs a defined, tested behaviour (spec 6.4: a missing tool fails with `tool-not-found` and must not crash the host). Which MCP transport to support first (a local process over standard input and output, or HTTP) is still open.

**How we'll know if this was right.** A test MCP server offering one query and one mutation drives a generated panel the same way the function table does: same results, same `tool-not-found` error with the list of tools, same pending defaults. Killing the server mid-call fails that call with an error and leaves the panel and the audio running.

**What actually happened.**
