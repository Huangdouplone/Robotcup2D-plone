// -*-c++-*-

/*!
  \file file_codec.h
  \brief 配置文件读取入口
  中文：对外仅声明 load_text_file。开源版随开源仓库附带本弱实现
       （保护目标仅=配置文件不可直接阅读），研发版解码器只存在于
       内部优势分支，不进入开源 main。接口完全一致，可互换。
*/

#ifndef RCSC_COMMON_FILE_CODEC_H
#define RCSC_COMMON_FILE_CODEC_H

#include <string>

namespace rcsc {

/*!
  \brief 读取配置文件全文（编码/明文对调用方透明）
  中文：成功时 out = 全文（已还原或原文），失败返回 false。
  \param file_path 配置文件路径
  \param out      输出：文件全文
  \return 是否成功读取
*/
bool
load_text_file( const std::string & file_path,
                std::string & out );

}

#endif
