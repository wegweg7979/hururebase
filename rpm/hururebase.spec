# hururebase.spec — a window onto hurubase, the rebase helper.
#
# hururebase (https://github.com/wegweg7979/hururebase, MIT) is a plain C++17
# CMake/Qt6 app, the same shape as hurutube.spec and hurureplay.spec in their own
# COPRs.
#
# hurubase itself is deliberately NOT a Requires: it is a standalone script the
# user keeps (or that the payload fetches into ~/.cache), and this app only
# discovers it — HURUBASE_BIN, ~/.local/bin, ~/Documents/GitHub/hurunagus-rebase,
# /usr/bin. Packaging it would pin a machine to one copy.

%global debug_package %{nil}

Name:           hururebase
Version:        0.1.3
Release:        1%{?dist}
Summary:        Plan and run hurubase rebases in a window

License:        MIT
URL:            https://github.com/wegweg7979/hururebase

Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

ExclusiveArch:  x86_64

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  desktop-file-utils
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
# The test drives a real pty, which means util-linux's script(1). A minimal mock
# buildroot does not carry it, so the first COPR attempt failed in %check.
BuildRequires:  util-linux

Requires:       rpm-ostree
Requires:       util-linux
Requires:       qt6-qtbase
Requires:       qt6-qtdeclarative
Requires:       qt6-qtwayland

%description
hururebase reads what hurubase would do and shows it: the booted deployment,
the targets hurubase knows, its own preflight plan (refusals, warnings, apply
path) verbatim, and the rebase run itself.

Privileged steps happen in the window only when sudo needs no password; when it
does, the app opens the same command in foot so the password never passes through
a GUI. hurubase's own [y/N] questions are shown as the question it printed, with
the answer going back over a pseudo-terminal.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=Release
%cmake_build

%install
install -D -m 0755 %{_vpath_builddir}/hururebase %{buildroot}%{_bindir}/hururebase
install -D -m 0644 pkgbuild/hururebase.svg \
  %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/hururebase.svg
install -D -m 0644 pkgbuild/hururebase.desktop \
  %{buildroot}%{_datadir}/applications/hururebase.desktop

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/hururebase.desktop
%ctest

%files
%license LICENSE
%doc README.md docs/window.png
%{_bindir}/hururebase
%{_datadir}/icons/hicolor/scalable/apps/hururebase.svg
%{_datadir}/applications/hururebase.desktop

%changelog
* Thu Dec 03 2026 wegweg7979 <diode-crumb-0h@icloud.com> - 0.1.3-1
- The binary reads its version from the spec, so `--version` and the package can no longer disagree.
* Thu Dec 03 2026 wegweg7979 <diode-crumb-0h@icloud.com> - 0.1.2-1
- script(1) is a runtime requirement and a build requirement: the pty is what makes
  hurubase's prompts answerable in the window, and a minimal mock buildroot does not
  carry util-linux, which is how %check failed the second COPR build. The test now
  skips with a message instead of failing when script(1) is absent, and the window
  says so when a run cannot get a pty.
* Thu Dec 03 2026 wegweg7979 <diode-crumb-0h@icloud.com> - 0.1.1-1
- The test binary is headless by ctest property (QT_QPA_PLATFORM=offscreen), not by
  whoever runs it. Without that, %check aborted in mock where no platform plugin
  exists, and the first COPR build failed at the last step for a reason that had
  nothing to do with the code.
* Thu Dec 03 2026 wegweg7979 <diode-crumb-0h@icloud.com> - 0.1.0-1
- First release: the plan is hurubase's own `--check` output, parsed into
  sections with its severity, so nothing here can disagree with the tool that
  would apply the rebase.
- The rebase runs under a pseudo-terminal (script -qfec), which is what makes
  hurubase's [y/N] questions appear in the window and the answers go back.
- Privilege is explicit: `sudo -n` runs in-window, anything else hands the same
  command to foot so a password never passes through the GUI.
- --list, --check REF and --json for scripts and agents; --target REF to open
  on a given address.
