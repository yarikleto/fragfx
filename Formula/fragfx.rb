# Written by .github/release.sh for each release. Do not edit it.
class Fragfx < Formula
  desc "Make movies from CS:GO demos"
  homepage "https://yarikleto.github.io/fragfx/"
  url "https://github.com/yarikleto/fragfx/releases/download/v0.11.0/fragfx-cli-0.11.0-macos.tar.gz"
  version "0.11.0"
  sha256 "005ecfb0edb7b9367489bea2006c4495e09e6d136849a889feb4aa0139e8ddc1"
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
