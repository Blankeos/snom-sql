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

[doc("Drive the app with real keys and check what happened to the data")]
e2e:
    scripts/dev
    scripts/e2e
    scripts/try-ask

[doc('Build dist/snom-sql.app')]
bundle:
    scripts/bundle.sh

[doc('Bump the version, tag it and release (patch, minor or major)')]
tag bump="":
    scripts/tag_and_release.sh {{ bump }}

[doc('Publish the current tag from this Mac, when GitHub has no Mac runner free')]
publish:
    scripts/publish.sh
