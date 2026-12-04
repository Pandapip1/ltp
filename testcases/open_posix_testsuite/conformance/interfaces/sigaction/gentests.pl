#!/usr/bin/perl -w

use strict;

# Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
# Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
# This file is licensed under the GPL license.  For the full content
# of this license, see the COPYING file at the top level of this
# source tree.



my (@signals) = ("SIGABRT", "SIGALRM", "SIGBUS", "SIGCHLD", "SIGCONT",
		 "SIGFPE", "SIGHUP", "SIGILL", "SIGINT", "SIGPIPE",
		 "SIGQUIT", "SIGSEGV", "SIGTERM", "SIGTSTP", "SIGTTIN",
		 "SIGTTOU", "SIGUSR1", "SIGUSR2", "SIGPOLL", "SIGPROF",
		 "SIGSYS", "SIGTRAP", "SIGURG", "SIGVTALRM", "SIGXCPU",
		 "SIGXFSZ");

my $mode = shift(@ARGV) // "";
die "Usage: $0 [--update-4-25|--check-4-25]\n"
    if @ARGV || $mode !~ /^(?:--update-4-25|--check-4-25)?$/;

sub read_source {
    my ($path) = @_;
    open my $file, "<", $path or die "Cannot read $path: $!\n";
    local $/;
    return <$file>;
}

sub write_source {
    my ($path, $source) = @_;
    open my $file, ">", $path or die "Cannot write $path: $!\n";
    print {$file} $source or die "Cannot write $path: $!\n";
    close $file or die "Cannot close $path: $!\n";
}

# The manifest fixes case numbers and effective signals independently of
# the legacy signal list. Hand-maintained cases stay outside the generator.
sub update_4_25 {
    my ($check) = @_;
    my %cases;
    my %templates = map {
        $_ => read_source("./templates/template_$_-1.in")
    } (4, 25);
    for my $line (split /\n/, read_source("./generated-4-25.txt")) {
        next if $line =~ /^#/;
        my ($family, $number, $signal) =
            $line =~ /^(4|25)-([1-9][0-9]*)\.c\s+(keep|SIG[A-Z0-9]+)$/;
        die "Invalid manifest row: $line\n"
            unless defined $family && $number <= 26;
        my $name = "$family-$number.c";
        die "Duplicate manifest case: $name\n" if exists $cases{$name};
        die "Unknown manifest signal: $signal\n"
            unless $signal eq "keep" || grep { $_ eq $signal } @signals;
        $cases{$name} = $signal;
    }

    die "Expected 52 manifest cases\n" unless keys(%cases) == 52;

    my $changed = 0;
    for my $family (4, 25) {
        for my $number (1..26) {
            my $name = "$family-$number.c";
            my $signal = $cases{$name} // die "Missing manifest case: $name\n";
            if ($signal eq "keep") {
                die "Missing hand-maintained case: $name\n" unless -f $name;
                next;
            }
            my $source = $templates{$family};
            $source =~ s/%%MYSIG%%/$signal/g;
            next if -f $name && read_source($name) eq $source;
            if ($check) {
                warn "Generated case differs: $name\n";
                $changed = 1;
            } else {
                write_source($name, $source);
            }
        }
    }
    return $changed;
}

my $drift = update_4_25($mode eq "--check-4-25");
exit $drift if $mode ne "";

my (%testcases, $prev);
$prev = "SIGALRM";

for my $fname (sort glob("./templates/*.in")) {
    next unless $fname =~ /template_([0-9]*)-.*\.in/;
    my $assertion = $1;

    if ($fname =~ m{/template_(?:4|25)-1\.in$}) {
        # Already generated from the manifest. Preserve downstream
        # assertion numbers and the legacy previous-signal cursor.
        $testcases{$assertion} += scalar @signals;
        $prev = $signals[-1];
        next;
    }

    my @template = split /(?<=\n)/, read_source($fname);
    print "Building source based on $fname\n";
    for my $signal (@signals) {
        my $source = "";
        for my $template_line (@template) {
            my $line = $template_line;
            $line =~ s/%%MYSIG%%/$signal/;
            $line =~ s/%%MYSIG2%%/$prev/;
            $source .= $line;
        }
        my $case = ++$testcases{$assertion};
        write_source("$assertion-$case.c", $source);
        $prev = $signal;
    }
}
