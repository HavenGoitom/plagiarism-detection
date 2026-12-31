#pragma once

namespace scpde {

// Exit 0 on a completed report, 1 on an analysis error, 2 on bad usage.
int runCommandLine(int argc, char** argv);

}  // namespace scpde
