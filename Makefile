
include init.mk
include config.mk

first: all

include $(SUBMAKE)

Rcsc_Deps		+=	$(patsubst %.o, %.d, $(Rcsc_Obj))
Player_Deps	+=	$(patsubst %.o, %.d, $(Player_Obj))
Coach_Deps		+=	$(patsubst %.o, %.d, $(Coach_Obj))
Trainer_Deps	+=	$(patsubst %.o, %.d, $(Trainer_Obj))

-include $(Rcsc_Deps)
-include $(Player_Deps)
-include $(Coach_Deps)
-include $(Trainer_Deps)


all: $(config_target) \
				   $(player_target) $(coach_target) $(trainer_target) \
				   disguise

#-------------------------------------------------------------------#
#  构建期配置编码：编译宿主端编码工具并对 data/ 运行时配置原地编码
#  （研发档 ver02，与 rcsc/common/file_codec.cpp 读取端位级互逆）。
#  幂等：已是编码格式的文件自动跳过，重复 make 不二次编码。
#  编码范围 = 运行时真读面：player.conf / coach.conf / formations-dt。
#  start 等启动脚本保持可执行明文，不在编码范围。
#-------------------------------------------------------------------#

Encoder_Target	:= file_encoder
Disguise_Files	:= data/player.conf data/coach.conf \
				   $(wildcard data/formations-dt/*.conf)

$(Encoder_Target): tools/file_encoder.cpp
	$(CXX) -O2 -Wall -o $@ $<

disguise: $(Encoder_Target)
	@./$(Encoder_Target) $(Disguise_Files)
	@echo ""
	@echo "### Config disguise done! ###"
	@echo ""


$(player_target): $(Rcsc_Obj)  $(Player_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Player success! ###"
	@echo ""

$(coach_target): $(Rcsc_Obj) $(Coach_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Coach success! ###"
	@echo ""


$(trainer_target): $(Rcsc_Obj)  $(Trainer_Obj)
	$(CXX) -L. -o  $@  $^

	@echo ""
	@echo "### Bulid Trainer success! ###"
	@echo ""






$(config_target): $(config_deps)


clean: cleansrc

distclean cleanall:
	@rm -rf $(Dst_ObjPath) $(Dst_Path) $(Rcsc_lib)
	@echo ""
	@echo "clean finish!"
	@echo ""

cleansrc: cleandata
	@rm -rf $(player_target) $(coach_target) $(trainer_target) $(Dst_SrcObj)
	@rm -rf $(Dst_Path)/$(Rcsc_lib) $(Dst_Path)
	@rm -rf $(Encoder_Target)
	@echo ""
	@echo "clean src finish!"
	@echo ""

.PHONY: all clean distclean cleanall cleansrc cleandata disguise


#End of Makefile
