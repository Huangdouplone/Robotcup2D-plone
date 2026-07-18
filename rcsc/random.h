// -*-c++-*-

/*!
  \file random.h
  \brief random utility Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_UTIL_RANDOM_H
#define RCSC_UTIL_RANDOM_H

#include <boost/random.hpp>

#include <algorithm> // min, max
// 中文：最小、最大
#include <iostream>
#include <ctime>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \class RandomEngine
  \brief random engine holder for boost.
*/
class RandomEngine {
public:
    //! alias of the randome engine object type.
    // 中文：随机引擎对象类型的别名。
    typedef boost::mt19937 base_type;
private:
    //! engine object
    // 中文：引擎对象
    base_type M_engine;

    /*!
      \brief default constructor

      default constructor is private, because this class is singleton.
      The random engine object is seeded by current time.
    */
    RandomEngine()
        : M_engine( std::time( 0 ) )
      { }

    //! not used for singleton.
    // 中文：单例模式下未使用。
    RandomEngine( const RandomEngine & );
    //! not used for singleton.
    // 中文：单例模式下未使用。
    RandomEngine & operator=( const RandomEngine & );

public:

    /*!
      \brief singleton interface.
      \return reference to the instance.
    */
    static
    RandomEngine & instance()
      {
          static RandomEngine s_instance;
          return s_instance;
      }

    /*!
      \brief apply new seed to random engine.
      \param value seed value
    */
    void seed( base_type::result_type value )
      {
          M_engine.seed( value );
      }

    /*!
      \brief get engine object
      \return reference to the random engine
    */
    base_type & get()
      {
          return M_engine;
      }
};

/*-------------------------------------------------------------------*/
/*!
  \class UniformRNG
  \brief template uniform random number generator class.
  DstType must be uniform type.
*/
template < typename DstType >
class UniformRNG {
public:
    //! alias of the result value type
    // 中文：结果值类型的别名
    typedef typename DstType::result_type result_type;
    //! alias of the generator function object type. engine type must be reference
    // 中文：生成器函数对象类型的别名。引擎类型必须为引用
    typedef boost::variate_generator< RandomEngine::base_type&,
                                      DstType > Generator;
private:
    //! random number generator object
    // 中文：随机数生成器对象
    Generator M_gen;

    //! default constructor must not be used
    // 中文：禁止使用默认构造函数
    UniformRNG();
public:
    /*!
      \brief construct with value range
      \param min minimum value
      \param max maximum value
     */
    UniformRNG( result_type min,
                result_type max )
        : M_gen( RandomEngine::instance().get(),
                 DstType( min, max ) )
      { }

    /*!
      \brief functional operator
      \return generated random value with range
     */
    result_type operator()()
      {
          return M_gen();
      }
};

//! alias of the uniform small int number generator
// 中文：均匀小整数生成器的别名
typedef UniformRNG< boost::uniform_smallint<> > UniformSmallInt;
//! alias of the uniform int number generator
// 中文：均匀整数生成器的别名
typedef UniformRNG< boost::uniform_int<> > UniformInt;
//! alias of the uniform real number generator
// 中文：均匀实数生成器的别名
typedef UniformRNG< boost::uniform_real<> > UniformReal;

}

#endif
