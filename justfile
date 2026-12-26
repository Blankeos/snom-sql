# Uses the Blood that package.blood pins. `blood` finds it by itself.
export PATH := env('PATH') + ":" + home_directory() + "/.blood/bin"

default:
    just --list

[doc('Run the app from source')]
run:
    blood run

[doc('Build build/snom-sql')]
build:
    mkdir -p build
    blood build --release -o build/snom-sql

test:
    blood test

[doc('Types only')]
check:
    blood check
