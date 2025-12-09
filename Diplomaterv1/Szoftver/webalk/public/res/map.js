let mapTitle = document.querySelector(".mapTitle");
let refreshDate = document.querySelector(".date");
let stepNumber = document.querySelector(".stepNumber");
let fallDetected = document.querySelector(".fallDetected");
let buttonPushed = document.querySelector(".buttonPushed");
let battery = document.querySelector(".batteryVoltage");
let address = document.querySelector(".address");

async function sendMqtt(topic, payload, {qos=0, retain=false} = {})
{
    console.log("Map send mqtt");
    const resp = await fetch("/publish", {
        method: "POST",
        headers: {"Content-Type": "application/json"},
        body: JSON.stringify({topic, payload, qos, retain})
    });

    if(!resp.ok)
    {
        const err = await resp.json().catch(() => ({}));
        throw new Error("Publish failed: " + (err.error || resp.statusText));
    }

    return resp.json();
}

window.addEventListener("DOMContentLoaded", async ()=>{
    let name = sessionStorage.getItem("selectedName");
    let lat = sessionStorage.getItem("latitude");
    let long = sessionStorage.getItem("longitude");

    mapTitle.textContent = name;

    if(!(lat === 'undefined' || long === 'undefined'))
        updateMap(lat, long);

    console.log("Kapott név:", name);
    console.log("Latitude:", lat);
    console.log("Longitude:", long);

    const obj = {device_id: "3869"};
    const jsonObj = JSON.stringify(obj);

    await sendMqtt(`getLatestData`, jsonObj, {qos:1});

});

let map = L.map('map').setView([46.200909, 20.107864], 17);
L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19
  }).addTo(map);

let marker = L.marker([46.200909, 20.107864]).addTo(map);

function updateMap(lat, lon)
{
    marker.setLatLng([lat, lon]);
    map.setView([lat, lon]);
}

async function reverseGeocodePhoton(lat, lon)
{
    const url = `https://photon.komoot.io/reverse?lat=${lat}&lon=${lon}`;
    const response = await fetch(url);

    if(!response.ok)
    {
        throw new Error(`Photon hiba: ${response.status}`);
    }

    const data = await response.json();

    return data;
} 

function parsePhotonResult(data)
{
    if(!data.features || data.features.length === 0)
    {
        return "Ismeretlen cím";
    }

    const props = data.features[0].properties;

    const street = props.name || "";
    const district = props.district || "";
    const city = props.city || props.town || props.village || "";

    console.log(street);
    console.log(district);
    console.log(city);

    address.textContent = city + /*" " + district + */" " + street;
}

const es = new EventSource("/events");

es.addEventListener("mqtt", async (e)=> {
    const {topic, message} = JSON.parse(e.data);
    
    const {device_id, latitude, longitude, altitude, stepcounter, fall_detected, button_pushed, battery_volts, time_utc} = message;

    lat = latitude;
    long = longitude;

    console.log("device_id:", device_id);
    console.log("latitude:", latitude);
    console.log("longitude:", longitude);
    console.log("altitude:", altitude);
    console.log("stepcounter:", stepcounter);
    console.log("fall_detected:", fall_detected);
    console.log("battery_volts:", battery_volts);
    console.log("time_utc:", time_utc);

    refreshDate.textContent = time_utc;
    stepNumber.textContent = stepcounter;
    fallDetected.textContent = fall_detected === false ? "Nem" : "Igen";
    buttonPushed.textContent = button_pushed === false ? "Nem" : "Igen";
    battery.textContent = battery_volts + "V";
    updateMap(lat, long);

    let data = await reverseGeocodePhoton(lat, long);
    parsePhotonResult(data);
});