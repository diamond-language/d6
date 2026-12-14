# Packages the d6-window helper packaging/build.sh has already built and staged; it
# compiles nothing itself. Build with packaging/build.sh rpm, which defines
# diamond_version, diamond_description and diamond_stage.
%global debug_package %{nil}

Name:           d6-lang-window
Version:        %{diamond_version}
Release:        1%{?dist}
Summary:        Desktop windows for d6 programs
License:        MIT
URL:            https://rolld6.codes

# The window cut and the helper speak one protocol, so they come from the same release.
# GTK 4 and WebKitGTK are found from the binary's own library needs.
Requires:       d6-lang = %{version}-%{release}

%description
%{diamond_description}

%install
cp -a %{diamond_stage}/. %{buildroot}/

%files
%{_bindir}/d6-window
%license %{_datadir}/licenses/d6-lang-window/LICENSE
