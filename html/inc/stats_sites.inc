<?php
// This file is part of BOINC.
// http://boinc.berkeley.edu
// Copyright (C) 2023 University of California
//
// BOINC is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License
// as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.
//
// BOINC is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public License
// along with BOINC.  If not, see <http://www.gnu.org/licenses/>.

// the following sites generate stats for a given CPID
//
$cpid_stats_sites = array(
    array("Aster",
        "https://aster.athena.org.tr/u/%s"
    ),
    array("Free-DC",
        "https://stats.free-dc.org/stats.php?page=userbycpid&amp;cpid=%s"
    ),
    array("BOINCstats",
        "https://boincstats.com/en/stats/-1/user/detail/%s"
    ),
);

// the following sites generate cross-project team stats based on CPID
//
$team_name_sites = array(
    array("https://stats.free-dc.org/stats.php?page=teambycpid&team=",
        "Free-DC",
        ""
    ),
    array("https://boincstats.com/en/stats/-1/team/detail/",
        "BOINCstats.com",
        "hashlc"
    ),
);

function get_host_sites() {
    return [
        [
            "https://aster.athena.org.tr/host/",
            "Aster",
            "aster_icon.png"
        ],
        [
            "https://boincstats.com/en/stats/-1/host/detail/",
            "BOINCstats.com",
            "boincstats_icon.png"
        ],
        [
            "https://stats.free-dc.org/stats.php?page=hostbycpid&cpid=",
            "Free-DC",
            "freedc_icon.png"
        ]
    ];
}

?>
