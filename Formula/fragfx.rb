# Written by .github/release.sh for each release. Do not edit it.
class Fragfx < Formula
  desc "Make movies from CS:GO demos"
  homepage "https://yarikleto.github.io/fragfx/"
  url "https://github.com/yarikleto/fragfx/releases/download/v0.12.0/fragfx-cli-0.12.0-macos.tar.gz"
  version "0.12.0"
  sha256 "4cdde210ee4cd38f68cfcb8169b3011a7ee9ebf9e70301a2da71a509aaade709"
  license "MIT"

  depends_on "ffmpeg"
  depends_on :macos

  def install
    # The program looks for the library next to itself.
    libexec.install "fragfx", "libafx.dylib"
    bin.install_symlink libexec/"fragfx"
    prefix.install "THIRD-PARTY-LICENSES.txt"
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/fragfx --version")
  end
end
