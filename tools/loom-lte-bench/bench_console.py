"""Launch the console next to the LoomLTEBench example."""

from pathlib import Path
import runpy


if __name__ == "__main__":
    example = Path(__file__).resolve().parents[2] / "examples/Internet/Connectivity/LoomLTEBench"
    runpy.run_path(str(example / "bench_console.py"), run_name="__main__")
