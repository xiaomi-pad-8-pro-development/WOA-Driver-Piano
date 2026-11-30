#pragma once
#include <IOKit/IOReturn.h>
static inline IOReturn OSKextLoadKextWithIdentifier(const char *id) { (void)id; return kIOReturnUnsupported; }
