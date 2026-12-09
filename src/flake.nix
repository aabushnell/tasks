{
  description = "env packages for task runtime demos";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs {
        inherit system;
        # NVIDIA :<
        config.allowUnfree = true;
      };

      cuda = pkgs.cudaPackages.cudatoolkit;

      mkEnv =
        { name, src, buildInputs ? [ ], linkFlags ? "", cxx ? "$CXX", std ? "-std=c++20"}:
        pkgs.stdenv.mkDerivation {
          inherit name buildInputs;
          version = "0.1.0";
          src = ./.;
          buildPhase = ''
            ${cxx} ${std} -O2 -shared -Xcompiler -fPIC -I. \
              -Xlinker --no-undefined \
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
          src         = "demo/cholesky/env.cu";
          std         = "-std=c++17";
          cxx         = "${cuda}/bin/nvcc "
                        + "-ccbin ${pkgs.cudaPackages.backendStdenv.cc}/bin/c++ "
                        + "-gencode arch=compute_89,code=sm_89 "
                        + "-I${pkgs.openblas.dev}/include -I${cuda}/include";
          buildInputs = [ pkgs.openblas cuda ];
          linkFlags   = "-L${pkgs.openblas}/lib -L${cuda}/lib "
                        + "-lopenblas -lcudart -lcublas -lcusolver "
                        + "-Xlinker -rpath -Xlinker ${pkgs.openblas}/lib:${cuda}/lib";
        };
      };
    };
}
