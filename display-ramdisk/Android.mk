# SPDX-License-Identifier: Apache-2.0
#
# Only normal Android uses this versioned first-stage module. init tries
# /lib/modules/<major>.<minor> before /lib/modules. Keep the two mode lists
# present and empty: a missing list would fall back to the *normal* list
# in the same directory and load the Android driver in recovery or charger.
ifeq ($(TARGET_DEVICE):$(PONG_SPLIT_DRM),Pong:true)
pong_mod_root := $(TARGET_VENDOR_RAMDISK_OUT)/lib/modules
pong_mod_android := $(pong_mod_root)/6.18
pong_mod_common := modules.load modules.alias modules.softdep modules.options modules.blocklist
pong_mod_pairs := $(foreach f,$(pong_mod_common),$(pong_mod_root)/$(f):$(pong_mod_android)/$(f)) \
    $(KERNEL_PREBUILT_DIR)/modules/msm_drm.ko:$(pong_mod_android)/msm_drm.ko

# Use the platform kernel file copier so signed modules stay byte-identical.
ALL_DEFAULT_INSTALLED_MODULES += $(call copy-many-files,$(pong_mod_pairs))
KERNEL_MODULE_COPY_FILES += $(KERNEL_PREBUILT_DIR)/modules/msm_drm.ko:$(pong_mod_android)/msm_drm.ko

$(pong_mod_android)/modules.load.recovery $(pong_mod_android)/modules.load.charger:
	@mkdir -p $(dir $@)
	$(hide) printf '# Use the unmodified /lib/modules list for %s mode.\n' $(patsubst modules.load.%,%,$(notdir $@)) > $@

# This pair has identical dependencies. Derive the early graph from depmod
# and change only the one provider. Reject missing or additional references.
$(pong_mod_android)/modules.dep: $(pong_mod_root)/modules.dep $(pong_mod_root)/msm_drm.ko $(pong_mod_android)/msm_drm.ko
	@mkdir -p $(dir $@)
	$(hide) awk '/\/lib\/modules\/msm_drm[.]ko/ { \
	    if ($$1 != "/lib/modules/msm_drm.ko:" || ++seen != 1) exit 1; \
	    sub(/^\/lib\/modules\/msm_drm[.]ko:/, "/lib/modules/6.18/msm_drm.ko:") \
	  } { print } END { if (seen != 1) exit 1 }' $< > $@.tmp && mv -f $@.tmp $@

ALL_DEFAULT_INSTALLED_MODULES += $(addprefix $(pong_mod_android)/,modules.dep modules.load.recovery modules.load.charger)
endif
