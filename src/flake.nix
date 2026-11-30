{
  description = "env packages for task runtime demos";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};

      mkEnv = { name, src, buildInputs ? [ ], linkFlags ? "" }:
        pkgs.stdenv.mkDerivation {
          inherit name buildInputs;
          version = "0.1.0";
          src = ./.;  # NOTE: filter with lib.fileset later
          buildPhase = ''
            $CXX -std=c++20 -O2 -shared -fPIC -I. \
              -Wl,--no-undefined \
              -o env.so ${src} ${linkFlags}
          '';
          installPhase = ''
            mkdir -p $out/lib
            cp env.so $out/lib/env.so
          '';
        };
    in {
      packages.${system} = {
        chol-env = mkEnv {
          name        = "chol-env";
          src         = "demo/cholesky/env.cpp";
          buildInputs = [ pkgs.openblas ];   # cblas + LAPACKE
          linkFlags   = "-lopenblas";
        };
      };
    };
}
