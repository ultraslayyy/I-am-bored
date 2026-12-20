# Athena

> [!NOTE]
> Athena has been moved to her own repository, [ultraslayyy/athena](https://github.com/ultraslayyy/athena). New developments will be made there and this directory will be left as an archive

Athena is a (currently) low-elo chess engine using a negamax searching algorithm.

## Project structure

Currently the project is structured as follows:
```
include/ -- definitions
src/ -- implementations
```

Where `include/` has the same folder structure as `src/`, to make it easier to find headers. Also in `include/` there are `.inl` files. `.inl` files in this project are used solely for the purpose of `constexpr` function implementations from inside the header. Any non-`constexpr` functions from the header are implemented inside `src/path/to/header.cpp`. This may mean searching more files, but it gives a consistent system of implementation, rather than sometimes `.inl` files containing non-`constexpr` implementations, so you're left guessing whether to check if the `.inl` file has everything, or if there's a `src/` implementation file for that.