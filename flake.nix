{
  description = "tasks-repo dev shell";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs =
    { nixpkgs, ... }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-darwin"
      ];
      forAllSystems = nixpkgs.lib.genAttrs systems;
    in
    {
      devShells = forAllSystems (
        system:
        let
          pkgs = import nixpkgs {
            inherit system;
            config.allowUnfreePredicate =
              pkg:
              builtins.elem (nixpkgs.lib.getName pkg) [
                "cccl"
                "cuda_crt"
                "cuda_cudart"
                "cuda_cuobjdump"
                "cuda_cupti"
                "cuda_cuxxfilt"
                "cuda_gdb"
                "cuda_nvcc"
                "cuda_nvdisasm"
                "cuda_nvprune"
                "cuda_nvrtc"
                "cuda_nvml_dev"
                "cuda_profiler_api"
                "cuda_sanitizer_api"
                "cuda-merged"
                "libcublas"
                "libcufft"
                "libcurand"
                "libcusolver"
                "libcusparse"
                "libnpp"
                "libnvjitlink"
                "libnvvm"
              ];
          };
          inherit (pkgs.lib) optionals optionalString;
          inherit (pkgs.stdenv.hostPlatform) isLinux isDarwin;
        in
        {
          default = pkgs.mkShell {
            packages =
              with pkgs;
              [
                # c
                gcc
                clang-tools
                bear

                # viz
                graphviz
                xdot
              ]
              ++ optionals isLinux [
                # BLAS
                openblas

                # CUDA
                cudaPackages.cuda_nvcc
                cudaPackages.cuda_cudart
              ]
              ++ optionals isDarwin [
                # void
              ];

            CUDA_PATH = if isLinux then pkgs.cudaPackages.cudatoolkit else "";
            CUDA_HOME = if isLinux then pkgs.cudaPackages.cuda_cudart else "";

            shellHook = optionalString isLinux ''
              # need to link with system libcuda driver :<
              export LD_LIBRARY_PATH=/run/opengl-driver/lib''${LD_LIBRARY_PATH:+:}$LD_LIBRARY_PATH

              # the things you make me do ???
              cat > .clangd <<EOF
              If:
                PathMatch: [.*\.cu, .*\.cuh]
              CompileFlags:
                Add:
                  - -xcuda
                  - --cuda-path=$CUDA_PATH
                  - --cuda-gpu-arch=sm_86
                Remove:
                  - -gencode*
                  - --generate-code*
                  - -rdc=*
                  - -Xcompiler*
                  - --forward-unknown-to-host-compiler
              EOF
            '';
          };
        }
      );
    };
}


