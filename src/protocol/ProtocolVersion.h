#pragma once

namespace highraven
{

// The version of the events and of the API that this build speaks. Every request carries it
// (docs/design.md, "Executables").
int protocolVersion();

// The request header that carries it.
inline constexpr char kProtocolHeader[] = "Highraven-Protocol";

} // namespace highraven
