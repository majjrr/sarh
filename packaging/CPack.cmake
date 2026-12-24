# CPack stages the regular install() rules. No build step needs sudo.
set(CPACK_PACKAGE_NAME "sarh")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Белопольский Степан Сергеевич")
set(CPACK_PACKAGE_CONTACT "Белопольский Степан Сергеевич <majjrr@users.noreply.github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/majjrr/sarh")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Writer reports and Doxygen documentation for C++")
set(CPACK_PACKAGE_DESCRIPTION "Edit report pages and generate documentation from local C++ sources with LibreOffice Writer, Doxygen and XeLaTeX. Includes Source fonts and Russian templates.")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_STRIP_FILES TRUE)
set(CPACK_PACKAGE_CHECKSUM SHA256)

# Include the renderer so a normal installation is ready to export.
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
# Ubuntu 24.04 includes the icon and image plugins in libqt6svg6. In 26.04 they are separate.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins, libarchive13t64, qt6-translations-l10n, libqt6svg6 (<< 6.10) | qt6-svg-plugins, doxygen (>= 1.9.8), doxygen-latex, texlive-xetex, texlive-lang-cyrillic, graphviz, poppler-utils, python3, libreoffice-writer")
if(Qt6_VERSION VERSION_LESS 6.5 AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
  # The release targets the 24.04 Qt 6.4 ABI. Noble provides the unversioned
  # package names via libqt6{gui,widgets,concurrent}6t64. Resolute dropped
  # those t64 names, so blindly using Noble's shlibdeps breaks upgrades.
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
  string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS
    ", libc6 (>= 2.38), libgcc-s1, libstdc++6 (>= 13), libqt6core6t64 (>= 6.4.2)"
    ", libqt6gui6 (>= 6.4.2), libqt6widgets6 (>= 6.4.2), libqt6concurrent6 (>= 6.4.2), libqt6svg6 (>= 6.4.2)")
else()
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
endif()
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qt6-wayland")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "doxygen-gui, doxyqml")

set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "MIT AND OFL-1.1")
set(CPACK_RPM_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION}")
set(CPACK_RPM_PACKAGE_RELOCATABLE OFF)
set(CPACK_RPM_SPEC_MORE_DEFINE "%global _buildhost localhost
%global __provides_exclude_from ^/usr/share/sarh/assets/fonts/.*$")
set(CPACK_RPM_PACKAGE_GROUP "Development/Tools")
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtbase-gui, qt6-qttranslations, libarchive, qt6-qtsvg, doxygen, doxygen-latex, texlive-xetex, texlive-changepage, texlive-collection-langcyrillic, graphviz, poppler-utils, python3, libreoffice-writer")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
  /usr/share/applications /usr/share/icons /usr/share/icons/hicolor
  /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps)
include(CPack)
