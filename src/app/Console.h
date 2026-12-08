#pragma once

#include <iosfwd>

void RunDemo(const char* name, std::ostream& output);
void RunPlayground(std::istream& input, std::ostream& output);
void RunConsole(std::istream& input, std::ostream& output);
void PrintHelp(std::ostream& output);
