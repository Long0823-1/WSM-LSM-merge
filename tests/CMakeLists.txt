if(NOT WIN32)
    add_executable(lsm_fresh_install_tests lsm_fresh_install_tests.cpp)
    target_link_libraries(lsm_fresh_install_tests PRIVATE lsm-appman)
    add_test(NAME lsm_fresh_install_tests COMMAND lsm_fresh_install_tests)
    add_executable(lsm_smbios_disk_import_tests lsm_smbios_disk_import_tests.cpp)
    target_link_libraries(lsm_smbios_disk_import_tests PRIVATE lsm-appman)
    add_test(NAME lsm_smbios_disk_import_tests COMMAND lsm_smbios_disk_import_tests)
    add_executable(lsm_vm_import_tests lsm_vm_import_tests.cpp)
    target_link_libraries(lsm_vm_import_tests PRIVATE lsm-appman)
    add_test(NAME lsm_vm_import_tests COMMAND lsm_vm_import_tests)
    add_executable(lsm_vm_import_export_contract_tests lsm_vm_import_export_contract_tests.cpp)
    target_link_libraries(lsm_vm_import_export_contract_tests PRIVATE lsm-appman)
    add_test(NAME lsm_vm_import_export_contract_tests COMMAND lsm_vm_import_export_contract_tests)
    add_executable(lsm_usb_cli_tests lsm_usb_cli_tests.cpp)
    target_link_libraries(lsm_usb_cli_tests PRIVATE lsm-appman)
    add_test(NAME lsm_usb_cli_tests COMMAND lsm_usb_cli_tests)
    add_executable(lsm_vm_catalog_cli_tests lsm_vm_catalog_cli_tests.cpp)
    target_link_libraries(lsm_vm_catalog_cli_tests PRIVATE lsm-appman)
    add_test(NAME lsm_vm_catalog_cli_tests COMMAND lsm_vm_catalog_cli_tests)
    add_executable(lsm_guest_session_tests lsm_guest_session_tests.cpp)
    target_link_libraries(lsm_guest_session_tests PRIVATE lsm-appman)
    add_test(NAME lsm_guest_session_tests COMMAND lsm_guest_session_tests)
    add_executable(lsm_guest_agent_install_tests lsm_guest_agent_install_tests.cpp)
    target_link_libraries(lsm_guest_agent_install_tests PRIVATE lsm-appman)
    add_test(NAME lsm_guest_agent_install_tests COMMAND lsm_guest_agent_install_tests)
    add_executable(lsm_guest_app_sync_tests lsm_guest_app_sync_tests.cpp)
    target_link_libraries(lsm_guest_app_sync_tests PRIVATE lsm-appman)
    add_test(NAME lsm_guest_app_sync_tests COMMAND lsm_guest_app_sync_tests)
    add_executable(lsm_shared_folders_tests lsm_shared_folders_tests.cpp)
    target_link_libraries(lsm_shared_folders_tests PRIVATE lsm-appman)
    add_test(NAME lsm_shared_folders_tests COMMAND lsm_shared_folders_tests)
    add_executable(lsm_guest_performance_tests lsm_guest_performance_tests.cpp)
    target_link_libraries(lsm_guest_performance_tests PRIVATE lsm-appman)
    add_test(NAME lsm_guest_performance_tests COMMAND lsm_guest_performance_tests)
    add_executable(lsm_import_job_state_tests lsm_import_job_state_tests.cpp)
    target_link_libraries(lsm_import_job_state_tests PRIVATE lsm-appman)
    add_test(NAME lsm_import_job_state_tests COMMAND lsm_import_job_state_tests)
    add_executable(lsm_cpu_pinning_tests lsm_cpu_pinning_tests.cpp)
    target_link_libraries(lsm_cpu_pinning_tests PRIVATE lsm-appman)
    add_test(NAME lsm_cpu_pinning_tests COMMAND lsm_cpu_pinning_tests)
    add_executable(lsm_shortcut_naming_tests lsm_shortcut_naming_tests.cpp)
    target_link_libraries(lsm_shortcut_naming_tests PRIVATE lsm-appman)
    add_test(NAME lsm_shortcut_naming_tests COMMAND lsm_shortcut_naming_tests)
    add_executable(lsm_gzip_inflate_tests lsm_gzip_inflate_tests.cpp)
    target_link_libraries(lsm_gzip_inflate_tests PRIVATE lsm-appman)
    add_test(NAME lsm_gzip_inflate_tests COMMAND lsm_gzip_inflate_tests)
    add_executable(lsm_updater_release_tests lsm_updater_release_tests.cpp)
    target_link_libraries(lsm_updater_release_tests PRIVATE lsm-appman)
    add_test(NAME lsm_updater_release_tests COMMAND lsm_updater_release_tests)
    add_executable(lsm_guest_script_lookup_tests lsm_guest_script_lookup_tests.cpp)
    target_link_libraries(lsm_guest_script_lookup_tests PRIVATE lsm-appman)
    add_test(NAME lsm_guest_script_lookup_tests COMMAND lsm_guest_script_lookup_tests)
    add_executable(lsm_csr_setup_tests lsm_csr_setup_tests.cpp)
    target_link_libraries(lsm_csr_setup_tests PRIVATE lsm-appman)
    add_test(NAME lsm_csr_setup_tests COMMAND lsm_csr_setup_tests)
    add_executable(lsm_qemu_img_tests lsm_qemu_img_tests.cpp)
    target_link_libraries(lsm_qemu_img_tests PRIVATE lsm-appman)
    add_test(NAME lsm_qemu_img_tests COMMAND lsm_qemu_img_tests)
    add_executable(lsm_fat_esp_tests lsm_fat_esp_tests.cpp)
    target_link_libraries(lsm_fat_esp_tests PRIVATE lsm-appman)
    add_test(NAME lsm_fat_esp_tests COMMAND lsm_fat_esp_tests)
    add_executable(lsm_linux_tests lsm_linux_tests.cpp)
    target_link_libraries(lsm_linux_tests PRIVATE lsm-core lsm-compositor lsm-services lsm-appman)
    add_test(NAME lsm_linux_tests COMMAND lsm_linux_tests)
    add_executable(lsm_qmp_input_tests lsm_qmp_input_tests.cpp)
    target_link_libraries(lsm_qmp_input_tests PRIVATE lsm-core)
    add_test(NAME lsm_qmp_input_tests COMMAND lsm_qmp_input_tests)
    find_program(LSM_TEST_BASH NAMES bash)
    if(LSM_TEST_BASH)
        add_test(NAME lsm_stage_installer_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-stage-installer-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest/provision/lsm-stage-installer.sh")
        add_test(NAME lsm_offline_setup_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-offline-setup-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest/provision/lsm-offline-setup.sh")
        add_test(NAME lsm_offline_repair_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-offline-repair-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest/provision/lsm-offline-repair.sh")
        add_test(NAME lsm_session_policy_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-session-policy-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest/agent/lsm-session-policy.sh")
        add_test(NAME lsm_tcc_grant_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-tcc-grant-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest/agent/lsm-tcc-grant.sh")
        add_test(NAME lsm_agent_install_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-agent-install-tests.sh"
            "${PROJECT_SOURCE_DIR}/src/lsm-guest-agent/install-in-guest-linux.sh")
        add_test(NAME lsm_agent_iso_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-agent-iso-tests.sh"
            "${PROJECT_SOURCE_DIR}/packaging/linux/agent-iso.sh")
        add_test(NAME lsm_installer_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-installer-tests.sh"
            "${PROJECT_SOURCE_DIR}/install.sh")
        add_test(NAME lsm_preserve_settings_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-preserve-settings-tests.sh"
            "${PROJECT_SOURCE_DIR}/packaging/linux/preserve-settings.sh")
        add_test(NAME lsm_goldengate_install_tests COMMAND "${LSM_TEST_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-goldengate-install-tests.sh"
            "${PROJECT_SOURCE_DIR}/packaging/linux/goldengate-install.sh"
            "${PROJECT_SOURCE_DIR}/packaging/linux/goldengate-boot-install.py"
            "${PROJECT_SOURCE_DIR}/packaging/linux/goldengate-kit-check.py")
    endif()
    find_program(LSM_TEST_PYTHON3 NAMES python3)
    if(LSM_TEST_PYTHON3)
        add_test(NAME lsm_arm64_preparer_tests COMMAND "${LSM_TEST_PYTHON3}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lsm-arm64-preparer-tests.py")
    endif()
    find_program(LSM_TEST_NODE NAMES node nodejs)
    if(LSM_TEST_NODE)
        add_test(NAME lsm_locale_catalog_tests COMMAND "${LSM_TEST_NODE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/locale-catalog-tests.mjs")
    endif()
    return()
endif()

add_executable(lsm_fresh_install_tests lsm_fresh_install_tests.cpp)
target_link_libraries(lsm_fresh_install_tests PRIVATE lsm-appman)
add_test(NAME lsm_fresh_install_tests COMMAND lsm_fresh_install_tests)

add_executable(lsm_core_tests lsm_core_tests.cpp)
target_link_libraries(lsm_core_tests PRIVATE
    lsm-core
    lsm-compositor
    lsm-services
    lsm-appman
)
add_test(NAME lsm_core_tests COMMAND lsm_core_tests)

add_executable(lsm_app_sync_tests lsm_app_sync_tests.cpp ../src/lsm-runtime/src/runtime_password.cpp)
target_link_libraries(lsm_app_sync_tests PRIVATE lsm-appman)
target_compile_definitions(lsm_app_sync_tests PRIVATE LSM_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/setup_assistant")
add_test(NAME lsm_app_sync_tests COMMAND lsm_app_sync_tests)

add_executable(lsm_qmp_input_tests lsm_qmp_input_tests.cpp)
add_executable(lsm_child_process_tests lsm_child_process_tests.cpp)
target_link_libraries(lsm_child_process_tests PRIVATE lsm-appman)
add_test(NAME lsm_child_process_tests COMMAND lsm_child_process_tests)
target_link_libraries(lsm_qmp_input_tests PRIVATE lsm-core)
add_test(NAME lsm_qmp_input_tests COMMAND lsm_qmp_input_tests)

add_executable(lsm_fullscreen_tests lsm_fullscreen_tests.cpp)
target_link_libraries(lsm_fullscreen_tests PRIVATE lsm-compositor)
add_test(NAME lsm_fullscreen_tests COMMAND lsm_fullscreen_tests)

add_executable(lsm_qmp_inheritance_tests lsm_qmp_inheritance_tests.cpp)
target_link_libraries(lsm_qmp_inheritance_tests PRIVATE lsm-core)
add_test(NAME lsm_qmp_inheritance_tests COMMAND lsm_qmp_inheritance_tests)

add_executable(lsm_runtime_storage_tests lsm_runtime_storage_tests.cpp)
target_link_libraries(lsm_runtime_storage_tests PRIVATE lsm-appman)
add_test(NAME lsm_runtime_storage_tests COMMAND lsm_runtime_storage_tests)

add_executable(lsm_smbios_disk_import_tests lsm_smbios_disk_import_tests.cpp)
target_link_libraries(lsm_smbios_disk_import_tests PRIVATE lsm-appman)
add_test(NAME lsm_smbios_disk_import_tests COMMAND lsm_smbios_disk_import_tests)

add_executable(lsm_vm_import_tests lsm_vm_import_tests.cpp)
target_link_libraries(lsm_vm_import_tests PRIVATE lsm-appman)
add_test(NAME lsm_vm_import_tests COMMAND lsm_vm_import_tests)
add_executable(lsm_vm_import_export_contract_tests lsm_vm_import_export_contract_tests.cpp)
target_link_libraries(lsm_vm_import_export_contract_tests PRIVATE lsm-appman)
add_test(NAME lsm_vm_import_export_contract_tests COMMAND lsm_vm_import_export_contract_tests)
add_executable(lsm_shared_folders_tests lsm_shared_folders_tests.cpp)
target_link_libraries(lsm_shared_folders_tests PRIVATE lsm-appman)
add_test(NAME lsm_shared_folders_tests COMMAND lsm_shared_folders_tests)
add_executable(lsm_guest_performance_tests lsm_guest_performance_tests.cpp)
target_link_libraries(lsm_guest_performance_tests PRIVATE lsm-appman)
add_test(NAME lsm_guest_performance_tests COMMAND lsm_guest_performance_tests)
add_executable(lsm_import_job_state_tests lsm_import_job_state_tests.cpp)
target_link_libraries(lsm_import_job_state_tests PRIVATE lsm-appman)
add_test(NAME lsm_import_job_state_tests COMMAND lsm_import_job_state_tests)
add_executable(lsm_cpu_pinning_tests lsm_cpu_pinning_tests.cpp)
target_link_libraries(lsm_cpu_pinning_tests PRIVATE lsm-appman)
add_test(NAME lsm_cpu_pinning_tests COMMAND lsm_cpu_pinning_tests)
add_executable(lsm_shortcut_naming_tests lsm_shortcut_naming_tests.cpp)
target_link_libraries(lsm_shortcut_naming_tests PRIVATE lsm-appman)
add_test(NAME lsm_shortcut_naming_tests COMMAND lsm_shortcut_naming_tests)
add_executable(lsm_gzip_inflate_tests lsm_gzip_inflate_tests.cpp)
target_link_libraries(lsm_gzip_inflate_tests PRIVATE lsm-appman)
add_test(NAME lsm_gzip_inflate_tests COMMAND lsm_gzip_inflate_tests)
add_executable(lsm_updater_release_tests lsm_updater_release_tests.cpp)
target_link_libraries(lsm_updater_release_tests PRIVATE lsm-appman)
add_test(NAME lsm_updater_release_tests COMMAND lsm_updater_release_tests)

add_executable(lsm_guest_script_lookup_tests lsm_guest_script_lookup_tests.cpp)
target_link_libraries(lsm_guest_script_lookup_tests PRIVATE lsm-appman)
add_test(NAME lsm_guest_script_lookup_tests COMMAND lsm_guest_script_lookup_tests)
add_executable(lsm_csr_setup_tests lsm_csr_setup_tests.cpp)
target_link_libraries(lsm_csr_setup_tests PRIVATE lsm-appman)
add_test(NAME lsm_csr_setup_tests COMMAND lsm_csr_setup_tests)
add_executable(lsm_qemu_img_tests lsm_qemu_img_tests.cpp)
target_link_libraries(lsm_qemu_img_tests PRIVATE lsm-appman)
add_test(NAME lsm_qemu_img_tests COMMAND lsm_qemu_img_tests)

add_executable(lsm_fat_esp_tests lsm_fat_esp_tests.cpp)
target_link_libraries(lsm_fat_esp_tests PRIVATE lsm-appman)
add_test(NAME lsm_fat_esp_tests COMMAND lsm_fat_esp_tests)

add_executable(lsm_usb_cli_tests lsm_usb_cli_tests.cpp)
target_link_libraries(lsm_usb_cli_tests PRIVATE lsm-appman)
add_test(NAME lsm_usb_cli_tests COMMAND lsm_usb_cli_tests)
add_executable(lsm_vm_catalog_cli_tests lsm_vm_catalog_cli_tests.cpp)
target_link_libraries(lsm_vm_catalog_cli_tests PRIVATE lsm-appman)
add_test(NAME lsm_vm_catalog_cli_tests COMMAND lsm_vm_catalog_cli_tests)
add_executable(lsm_guest_session_tests lsm_guest_session_tests.cpp)
target_link_libraries(lsm_guest_session_tests PRIVATE lsm-appman)
add_test(NAME lsm_guest_session_tests COMMAND lsm_guest_session_tests)
add_executable(lsm_guest_agent_install_tests lsm_guest_agent_install_tests.cpp)
target_link_libraries(lsm_guest_agent_install_tests PRIVATE lsm-appman)
add_test(NAME lsm_guest_agent_install_tests COMMAND lsm_guest_agent_install_tests)
add_executable(lsm_guest_app_sync_tests lsm_guest_app_sync_tests.cpp)
target_link_libraries(lsm_guest_app_sync_tests PRIVATE lsm-appman)
add_test(NAME lsm_guest_app_sync_tests COMMAND lsm_guest_app_sync_tests)

find_program(LSM_TEST_BASH NAMES bash PATHS "${PROJECT_SOURCE_DIR}/toolchains/msys64/usr/bin" NO_DEFAULT_PATH)
if(LSM_TEST_BASH)
    add_executable(lsm_recovery_script_tests lsm_recovery_script_tests.cpp)
    target_link_libraries(lsm_recovery_script_tests PRIVATE lsm-appman)
    add_test(NAME lsm_recovery_script_tests COMMAND lsm_recovery_script_tests "${LSM_TEST_BASH}")
    add_test(NAME lsm_stage_installer_tests COMMAND "${LSM_TEST_BASH}"
        "${CMAKE_CURRENT_SOURCE_DIR}/lsm-stage-installer-tests.sh"
        "${PROJECT_SOURCE_DIR}/src/lsm-guest/provision/lsm-stage-installer.sh")
endif()
