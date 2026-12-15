#pragma once
#ifdef DAEDALUS_FAULT
inline constexpr bool frameClock = true;
#else
inline constexpr bool frameClock = false;
#endif
