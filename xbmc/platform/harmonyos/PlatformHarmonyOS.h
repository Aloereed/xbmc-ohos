/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "platform/posix/PlatformPosix.h"

#include <memory>

class CHarmonyAVSession;

class CPlatformHarmonyOS : public CPlatformPosix
{
public:
  bool InitStageOne() override;
  bool InitStageTwo() override;
  void DeinitStageTwo() override;

private:
  std::unique_ptr<CHarmonyAVSession> m_avSession;
};
