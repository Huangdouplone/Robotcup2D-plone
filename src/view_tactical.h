// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////
// 中文注释：本文件定义“战术视野”行为（View_Tactical）的对外接口。
// 作用：每周期决定球员该用多宽的视觉（WIDE/NORMAL/NARROW），
//       以在“看得广”与“看得多（高频低噪）”之间权衡。
// 详见同名 .cpp 实现；07-08 修复（球丢失时强制 WIDE 重新目视锁定）
// 的核心逻辑也在 .cpp 的 doDefault / execute 中。

#ifndef VIEW_TACTICAL_H
#define VIEW_TACTICAL_H

#include <rcsc/player/soccer_action.h>

// 战术视野行为：继承自 rcsc 的 ViewAction（视觉指令动作）。
// 由 SamplePlayer 每周期调用，返回应设置的视野宽度。
class View_Tactical
    : public rcsc::ViewAction {
private:

public:

    // 每周期入口：根据场上状态决定并下发视野宽度，返回是否成功执行。
    bool execute( rcsc::PlayerAgent * agent );


    // 克隆自身（工厂/拷贝场景用，符合 Action 接口约定）。
    ViewAction * clone() const
      {
          return new View_Tactical;
      }

private:

    // 默认视野决策（绝大多数周期走这里）：依据球位精度/丢失周期数
    // 在 WIDE/NORMAL/NARROW 间选择，并修复“球掉出视野锥后永远找不回”的问题。
    bool doDefault( rcsc::PlayerAgent * agent );
    // 我方门将开任意球时的专用视野策略（用于全场扫描找接应点）。
    bool doOurGoalieFreeKick( rcsc::PlayerAgent * agent );

};

#endif
