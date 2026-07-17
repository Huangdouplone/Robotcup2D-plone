// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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

// 【中文说明】本文件定义 PeriodicCallback 抽象回调类。
// 它作为周期性回调的接口：每个仿真周期都会调用 execute()，
// 直到在 execute() 内部调用 setFinished() 来结束该回调的生命周期。

#ifndef RCSC_COMMON_PERIODIC_CALLBACK_H
#define RCSC_COMMON_PERIODIC_CALLBACK_H

#include <boost/shared_ptr.hpp>

#include <vector>

namespace rcsc {

/*!
  \class PeriodicCallback
  \brief abstract callback which are called every cycle periodically
*/
// 【中文】PeriodicCallback：每个仿真周期被周期性调用的抽象回调类。
class PeriodicCallback {
public:

    //! smart pointer type
    // 中文：智能指针类型
    typedef boost::shared_ptr< PeriodicCallback > Ptr;

    //! container type
    // 中文：容器类型
    typedef std::vector< PeriodicCallback::Ptr > Cont;

private:

    //! flag variable to determine the callback lifetime.
    bool M_finished;

protected:

    /*!
      \brief protected constructor.
     */
    PeriodicCallback()
        : M_finished( false )
      { }

public:

    /*!
      \brief virtual destructor
    */
    virtual
    ~PeriodicCallback()
      { }

protected:

    /*!
      \brief this method will be called every cycle unless setFinished() is called in this method.
    */
    // 中文：每个周期都会调用此方法，除非在本方法内调用了 setFinished()。
    virtual
    void execute() = 0;

    /*!
      \brief kill the callback lifetime.
     */
    // 中文：结束回调的生命周期（标记 finished）。
    void setFinished()
      {
          M_finished = true;
      }

private:

    /*!
      \brief get the lifetime status flag.
      \return callback's lifetime status.
     */
    // 中文：获取生命周期状态标记；返回回调是否仍存活。
    bool isFinished() const
      {
          return M_finished;
      }

public:


    /*!
      \brief static method for algorithm. just call p->execute().
      \parram p called object.
     */
    static void call_execute( Ptr & p )
      {
          p->execute();
      }

    /*!
      \brief static method for algorithm. just call p->finished().
      \parram p checked object.
      \return the value of p->finished()
     */
    static bool is_finished( const Ptr & p )
      {
          return p->isFinished();
      }

};

}

#endif
