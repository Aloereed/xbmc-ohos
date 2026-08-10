/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <string>

class CHarmonyFileAssociation
{
public:
  static bool Queue(const std::string& uri);
  static void SetReady(bool ready);
};
