/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "platform/posix/PlatformPosix.h"

class CPlatformHarmonyOS : public CPlatformPosix
{
public:
  bool InitStageOne() override;
};
