"""Baseline A: all-stream liveness, packet quality, capture age and ordering."""

from sim.baseline_quality import quality


def evaluate(observations, now, epoch, sessions, history, started, config, _registration, _settings):
    return quality(observations, now, epoch, sessions, history, started, config)
